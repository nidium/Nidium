# Audio and video (`src/AV`)

## Decode threads

Each audio source that reads a file or a stream has its decode thread
(`AudioSource::decodeThread()`), which fills the ring buffer of the source and sleeps when it's full; `wakeup()` is
called by what gives it work (open, seek, play, a block read by the graph). The reads of FFmpeg block in
`AVStreamReader::_read()` until the main thread has the data; `finish()` makes them fail at once, so always call
it before joining a thread (the main thread would wait for a read that waits for it).

## Video

A video has its decode thread, which fills a buffer of 16 frames; the main thread displays them with a timer
(`Video::displayFrame()`): the next picture stays in the buffer until the clock of the video reaches its time
(`Video::clockNow()`), and the ones that are late are dropped only when a later one is due too. The clock is
what is heard of its sound (`AudioSource::getHeardClock()`) while some gets to the device, and the time that
passed otherwise (no sound, none at this place of the file, a sound that ends first). The first picture after
`play()` or a seek is displayed at once and starts the sound: the next ones wait until it's heard (0.2 s with
the speakers of a display). The sound of a video never keeps the graph waiting
(`VideoAudioSource::isReady()`), and the graph wakes the decode thread when it took a block (`wakeup()`). It also decodes the audio of the video: what it shares with the main thread (the audio source,
the queue of audio packets) is used under `m_AudioLock`. A round of this thread decodes one picture, then
the sound, and goes on without waiting while the buffer has room: pictures that take longer to decode than
they last never fill it, and the sound must not wait for that. It reads packets in advance, 64 of each stream
(`Video::PacketQueue`, which owns them), and no more once one stream has 512 or 64 MB wait: the other may
have none in this part of the file. The audio source of a video takes its packets from there
(`VideoAudioSource::buffer()`), in a packet of its own like any source.

## The audio graph

The graph is run by the queue thread (`Audio::processQueue()`), one block per round, and only when every source that
plays has a block (`isReady()`): a source that doesn't play gives silence, and one that ends gives what it has
left, which is rarely a block. Each node owns one block per channel (`m_Frames`): a round goes through the nodes
in order (`Audio::m_Order`), each one gets the sum of what its inputs are wired to in its frames (`AudioNode::run()`)
and works there (`process()`). A wire is two entries, in the list of the output it comes from and in the one of
the input it goes to (`NodeLink::m_Wires`). Each time a wire or a node comes or goes, with the queue locked,
`Audio::updateGraph()` computes which nodes are processed (`m_IsConnected`: a way to a source and a way to a
target) and their order: a node after the ones it's fed by. In a loop one of them goes first and reads the block
the other made at the round before: a feedback is a block late.
swresample converts the samples to what the graph uses (float, the channels of the source node, sample rate of
the output). The clock of a source (`getClock()`) is what is heard of its file now: each block the graph takes
from a source is known in the file and in what the graph gave to the output (`m_AnchorPts`, `m_AnchorFrame`,
`Audio::m_FramesQueued`), and `Audio::getHeardFrame()` tells which of these frames is heard, from what the
callback of the device took, when, and the latency of the device. It moves with the time (counting what waits
in the buffers moved by steps of 10 ms). A source that doesn't play is where it will go on from.

## The output

The sound goes out through an `AudioOutput` (`AudioOutput.h`): the default device of the system, opened when the
`target` node is created, which asks for its samples in a callback of one of its threads. It's the only code
that knows the library behind, one file each (`AudioOutputCubeb.cpp`, `AudioOutputPortAudio.cpp`, chosen by
`NIDIUM_AUDIO_BACKEND`); the rest of `src/AV` builds without either (`RingBuffer.h` is nidium's). Between the
graph and the device, a ring buffer of interleaved samples: the queue thread writes a block while less than
what the device asks for at once plus one block waits there (`Audio::canWriteFrame()`), so a round that comes a
period late isn't a gap. A block is 1024 frames by default and the sample rate is the one of the device
(`Audio.getContext(bufferSize, channels, sampleRate)` chooses otherwise). `Audio::getLatency()` is what waits
there plus what the device says it takes (`AudioContext.latency`; 0.11 s with the speakers of a display, most of
it the device), and is what the clock of a source subtracts. `AudioContext.underruns` counts the times the
device got less than it asked for while a source played: tests can tell a gap without hearing it. It counts from
when the device has all it can take (`m_Feeding`): what it asks while the first blocks of a sound are being made
isn't a gap (it was counted as one, once in 60 starts, until 2026-12-21).

On macOS and iOS the queue thread has a deadline, not only a priority (`DeadlineThread` in `Audio.cpp`): a time
constraint, and a work interval of the audio system that each round starts and finishes. A thread that works a
fraction of a millisecond from time to time was given a slow core at a low frequency. Measured on 2026-12-21 with four
`custom-source` nodes that add eight sines, blocks of 256 frames (5.3 ms), two runs of each: a round 148-163 µs with
the priority alone and 63-70 µs with the deadline (99%: 252-264 and 111-113, the worst: 277-294 and 122-131).
On Linux it has neither: `Core::PrioritizeThread()` does nothing there (`Core/Thread.cpp`, where it says why), a
thread being unable to raise its own priority without `CAP_SYS_NICE`. So the queue runs at the priority of
everything else and what it measures above is the macOS figure, not a figure for Linux, where nobody has taken one.

On macOS cubeb plays with its backend in Rust (`AudioContext.backend` is `"cubeb/audiounit-rust"`), the one
Firefox uses and the only one that is maintained: a repository of its own, fetched as a dependency, copied
in the sources of cubeb and built by cargo with the crates its `Cargo.lock` names (downloaded when cmake
configures; bindgen needs the libclang of Xcode), without the private APIs of CoreAudio. The older one in
C++ is in the library too, and is the only one with `-DNIDIUM_CUBEB_RUST=OFF` (`"cubeb/audiounit"`; cubeb
says it will remove it). The executable then has two Rust libraries (three with a native module in Rust), this one
and the host of Stylo (`NIDIUM_STYLO`), each with its copy of the standard library: the linker warns about two
duplicate symbols (`rust_eh_personality`, `EMPTY_PANIC`) and keeps one, which is fine as long as all are built
by the same rustc.

On Linux cubeb plays with its PulseAudio backend in C, patched (`patch/cubeb_pulse_latency.patch`): it
asserted that the server never tells a negative latency, in a file that keeps its assertions in every build,
and PipeWire tells one now and then (seen once, four minutes into a session, with a visualizer drawing; the
process ended with `Assertion '!negative' failed`). The call fails instead, and the output gives the latency
it was told last (`AudioOutputCubeb.cpp`), so that the clocks don't jump. Not reproduced on purpose: the
patched build wasn't seen getting such an answer.

On Windows cubeb plays and listens with WASAPI (`"cubeb/wasapi"`). It needs COM on the thread that calls it, and aborts
the process without: the devices are listed on a thread of the tasks, so every context is made by `AudioCubeb_Init()`, which starts COM for all the
threads (2026-12-26: `Audio.getOutputs()` before any sound crashed, and so did a machine without a device). The queue thread has the scheduling of what makes sound ("Pro
Audio" of MMCSS, as cubeb's own thread). Measured on 2026-12-25 with the default block, a device at 48 kHz: 0.08 to 0.1 s of latency, no
underrun with the main thread busy 60 ms out of 65. Seen and heard the same day (`dom-showcase`: a film in 4K at 60 pictures per second,
music): smooth, clean. The microphone wasn't tried (the suites open the devices of the tests), nor a default
device that changes.

On iOS (`NIDIUM_AUDIO_BACKEND=audiounit`, the only one there, `AudioContext.backend` is `"audiounit"`) the output
and the microphone are the AudioUnit of the system that is both (RemoteIO, `AV/AudioUnit.mm`): cubeb doesn't build
for iOS (its AudioUnit backend calls the HAL of macOS everywhere, 159 errors). The session of the application
(`AVAudioSession`) plays (the switch of the phone doesn't silence it), and plays and records once a microphone
was opened, which is kept (changing the category stops what plays for a moment); the rate and the latency asked
are preferences it follows as it can. There is one output, where the session routes the sound, and the
microphones are the inputs of the session (`setPreferredInput:`). An interruption (a call) is a lost
microphone; for the output, the end of an interruption makes the session active again and starts the unit.
What the sound is among the others is `AudioOutput::SessionType` (2026-12-19: `Audio.sessionType`, and
`navigator.audioSession.type` in a document, the names of the Audio Session API of Safari plus `"mixed"`):
`SessionCategory()` makes the category and its options from it (`Playback`, `MixWithOthers`, `Ambient`,
`DuckOthers`, `PlayAndRecord` once a microphone is open), applied at once if a session was started
(`AudioOutput::ApplySession()`; a no-op for cubeb and PortAudio). A reset of the media services of the system
(`AVAudioSessionMediaServicesWereResetNotification`: their daemon died) makes the output build a new unit with
what it was opened with (`start()`), and the microphone is lost, as in an interruption. Neither was seen on a
phone yet: a reset can be caused from the settings of the developer (Reset Media Services). Played
on an iPhone on 2026-12-18 (onde, its records from a native module through a `custom-source` node: play, pause,
seeks, the next record, nothing heard wrong). Video and the microphone on the same phone on 2026-12-19, by hand:
1080p at 60 pictures per second in H.264 and HEVC 10 bits HDR (VideoToolbox), the sound in sync with the
picture (a flash and a beep each second); the microphone is "iPhone Microphone", 48 kHz, mono, blocks of 20 ms,
22 ms of latency, iOS asks the first time, and what was recorded plays back through a `custom-source` node. An
interruption and a change of route weren't tried. The category is `Playback` once something plays, which stops the music of
the other applications: an application can't choose another (ambient, mixed) yet (`ROADMAP.md`).

## The analyser

`AudioNodeAnalyser` (`"analyser"`, December 2026) is for what draws the sound at each frame (Onde's scope, the
spectrum of MilkDrop): its inputs go through, and the queue thread copies each block in a ring per input (65536
frames) at the frame of the graph it will be (`m_FramesQueued` when it's processed: a round that doesn't reach
the output is made again on the same frames, a round it wasn't in is silence). `getSamples()` and
`getSpectrum()` read on the thread of JS the window that ends with `Audio::getHeardFrame()`, what is heard now,
never what the queue thread may be writing (a margin of 16384 frames); the transform is a radix 2 in place, with
the window of Hann or none. Measured on an iPhone 18 Pro Max (2026-12-19, interpreted JS): reading 2 × 1024 samples
and three transforms of 1024 in JS took 4.2 ms a frame in MilkDrop, and Onde did one more for its own bands.

`Audio::deviceLatency()` keeps what the device says it takes for 250 ms: the analysers, the clocks of the sources
and `AudioContext.latency` ask it at each frame, and on iOS it's two properties of `AVAudioSession`, 0.3 ms each
time (`AudioContext.latency` cost 0.6 ms a frame to Onde).

## The microphone, devices, what threads share

The microphone (`AudioInput.h`, December 2026) is apart from the graph: `AudioInput` is the device (`AudioInputCubeb.cpp`,
`AudioInputPortAudio.cpp`, and the ones of the tests, `test:…`, in `AudioInput.cpp`), `AudioCapture` cuts what it
hears in blocks for the thread of the loop (a ring buffer, one message at a time), `Binding/JSAudioInput.cpp` is
`Audio.openInput()`: found and opened by a worker, the permission of macOS asked in between (`AudioPermission.mm`).
`AudioDevice::List()` asks the system, with a context of its own, and `Audio::setOutputDevice()` changes the output
under a graph that plays.
cubeb follows the default device when it changes (not tried), PortAudio doesn't. What the threads of `src/AV`
share without a lock is atomic (the flags of a source, its clock). The tests of what is played
(`tests/jsunittest/AV/Graph.js`) listen with a custom node, before a gain of 0: nothing is heard.

## Echo, noise and level of the microphone

`openInput({ echoCancellation, noiseSuppression, autoGainControl })` (December 2026, for Void in Onde: an assistant
that listens while music plays) runs the audio processing of WebRTC (`AV/InputProcessing.cpp`: AEC3, the noise
suppression at `kModerate` (`kHigh` until 2026-12-24: a voice over music lost to it), AGC2 digital, and the high-pass filter with any of them) on the thread of the input
device, 10 ms at a time, before the ring of `AudioCapture`. Not as a node: the echo has to be aligned in time
with what the speakers play, which only the engine knows, and the microphone isn't in the graph.

- What is removed is `EchoReference`, one for the process: the callback of the output (`Audio::OutputCallback()`)
  writes there what it gives to the device (the first two channels, 2.7 s kept) and when it's heard (the time of
  the callback and `deviceLatency()`, which the queue thread keeps fresh while a microphone listens), only while
  one does. `NIDIUM_MUTE` is applied after it, in the callback (it was a volume of 0 in the queue thread): what
  would be played is still what is removed, which the tests use.
- Before each block, what was played until what the microphone heard at the end of it (its time minus the
  latency of the input, kept by the loop thread: `latency()` can't be asked from the callback), plus 30 ms, is
  given to `ProcessReverseStream()` by blocks of 10 ms of the output. The echo always comes after what makes it;
  AEC3 finds the rest of the delay itself. The two rates can differ (48 kHz played, 16 kHz heard): WebRTC
  converts. 10 ms of an output at 22050 Hz aren't a number of frames: it's given at twice its rate (up to 8 times
  for another rate), between its frames, which keeps the echo a linear filter of it (25.7 dB removed in the test
  run after `AV/AudioContext.js`, which leaves a context at 22050 Hz). The microphone itself must be at a
  multiple of 100.
- Measured (2026-12-19, macmax): the echo of a song (a linear room: 40 ms, 0.3), 25 dB less after 2 s
  (`AV/AudioInput.js`, with `test:echo`); offline, a voice over the music lost 0.4 to 2.8 dB. A real speaker
  distorts, which only the suppression after the linear filter removes: not measured with a real room yet.
  0.05 to 0.09 ms of processing per 10 ms at 16 kHz.
- `NIDIUM_AUDIO_DUMP=<directory>` (`AudioDump`): each microphone opened writes `mic-<pid>-<n>-heard.wav` (what the
  application gets, processed or not), and with processing `-raw.wav` (before it), `-echo-<n>.wav` (what was given
  as the echo, at the rate WebRTC was told) and `.txt` (per block of 10 ms: the blocks of echo given before it, the
  latency of the input, the frame heard). Float WAVs whose sizes are written again each second: they can be played
  while they grow. To listen to what an application heard, and to measure the echo afterwards (its delay by
  correlation with the echo given, its coherence: how much a linear filter can remove at most).
- First room, 2026-12-19, macmax with the Studio Display XDR (its speakers and its microphone, both processed by
  the display: an array of six speakers, and three microphones that form a beam): the echo comes 80 ms after it's
  given, the same for 50 s (the timing holds), but its coherence with what was played is 0.1 to 0.5 (0.99 for a
  linear echo): a linear filter can remove 1 to 3 dB of it. WebRTC removed 30 to 45 dB in most seconds by
  suppressing, voices with it, and let the music through when it was loud. Not tried yet: the speakers and the
  microphone of a MacBook, the voice unit of Apple (see ROADMAP).
- What was hit: synthetic signals measure badly. White noise is stationary, and AEC3 takes it for the noise of the
  room (comfort noise at its level: 20 dB less although the linear filter removed 99 dB); sines and chords
  without noise give an ambiguous delay (nothing removed). A song does. `test:echo` follows the output without a
  gap, as a real microphone: one that placed each block from the clock moved the echo by a millisecond at
  each block, and only 11 dB were removed.

## Custom nodes

The JS of the `custom` and `custom-source` nodes runs on the queue thread, in a context of its own
(`JSAudioContext::createContext()`) that has the standard classes, `console` and `ctypes`: a node can ask a
native library for its samples at each block (how `~/dev/nidium-demo/demos/onde-vue` plays what a library decodes),
`AV/Graph.js` has a test of it.
The object given to a processor (`AudioNodeFrame`, `JSAudioNodeBuffers`) and its arrays are made at the
first block and kept by the node until it shuts down (`m_Buffers`, rooted): each block is copied in their
memory (`load()`), and an array of `data` the processor replaced, or a `data` it shortened, gets the node's
arrays back. Until 2026-12-20 they were made at each block, on the audio thread: 41 us per call, 29 since
(4 `custom-source` and 4 `custom` nodes, 2 channels, JS included, Mac).

## The other output

After changing `src/AV`, also run its suites with the other output: `cmake --preset release -B build/portaudio
-DNIDIUM_AUDIO_BACKEND=portaudio -DNIDIUM_SERVER=OFF -DNIDIUM_BIN_DIR=$PWD/bin-portaudio`.

## Seeking

A source (a `source` node, a `Video`) does one seek at a time, in its decode thread: `position` set meanwhile
is ignored, and its `seek` event tells when it's done (`SOURCE_EVENT_SEEK`). A `Video` then shows the picture
that is on screen at the time asked (`Video::seekInternal()`: the file is read from the keyframe before, and
the pictures before that one are decoded and left out; a time less than a second after what was decoded is
reached from there), the last one for a time after it. Its sound is paused from the time a seek is asked
until that picture is displayed: a source that plays and has no block keeps the whole graph waiting
(`isReady()`), and every other sound with it. A `Video` that plays, is being opened or seeks (`AVSource::seekPending()`, until its `seek` event: a paused one that seeks was collected before it, found by the debug V8 with `--stress-incremental-marking`, 2026-12-19) is a root (`JSVideo::updateRoot()`); otherwise it's collected
with its canvas when nothing refers to it. Durations are in seconds with their decimals (they were truncated)

## FFmpeg and the video frames

- FFmpeg: `src/AV` uses `avcodec_send_packet()`/`avcodec_receive_frame()` and owns its `AVCodecContext`. At the end of a
  file the decoders are drained (`m_Draining`): any seek has to flush them before they accept packets again. A source
  reading through its own `AVIOContext` frees it with `freeIOContext()`, FFmpeg doesn't. Durations and metadata
  can differ from one FFmpeg version to another (`comment-eng`, start time of Ogg files): three tests have such values.
- A seek of `Video` can be asked while the decode thread fills the buffer of frames: frames have the serial of their seek
  (`m_SeekSerial`) and `display()` drops the old ones.
- Video frames aren't copied nor converted by the CPU: the frames of the pool (`Video::m_Frames`) refer to the buffers of
  the decoder, and `Graphics::VideoFrameImage()` makes a Skia YUV image of one (the GPU converts to RGB when it's
  drawn, with the matrix and the range of the frame: BT.601/709/2020, limited or full). On macOS, H.264/HEVC/VP9... are
  decoded by VideoToolbox (`hw_device_ctx`) and the two planes of the IOSurface of a frame are textures of Metal
  (`MetalContext::WrapIOSurface()`), or rectangle textures of OpenGL (`CGLTexImageIOSurface2D`), so a frame never
  leaves the GPU. On Windows, Direct3D 11 decodes them (`av1` too, which has no other decoder), with the device that draws: a frame is a
  slice of the texture array of the decoder, which can't be read by a shader. The GPU copies it to a texture of ours when it's displayed
  (`D3D11Context::WrapVideoFrame()`: NV12 or P010, whose planes are two textures for Skia), used again for a next picture. Its array is
  allocated once, when the decoder starts: `extra_hw_frames` is what waits in our buffer plus the ones held elsewhere (being displayed,
  being decoded...). Too few and pictures are lost ("Static surface pool size exceeded", one in five of an AV1 file). 8 pictures wait
  above 1080p rather than 16. A device that is lost: `Video::DeviceLost()`, another decoder, from the keyframe before.
  Measured on 2026-12-25 (RTX 4080 SUPER): 4K at 60 pictures per second with its sound, H.264, HEVC 10 bits, VP9 and AV1, 5 s of each, none
  dropped; 2 s of processor for the four, 16 s when it decodes (without AV1). `NIDIUM_NO_HW_DECODING=1` decodes with the CPU (several threads): its planes are uploaded as
  they are. A video of 10 bits is drawn the same way, with textures of 16 bits: the planes of VideoToolbox have
  the 10 bits in the high ones, and the planes the decoders of the CPU give (the samples in the low bits) are
  first made planes of 16 bits by swscale (`Video::convertFrame()`: a shift, 4K at 24 pictures per second was 6
  when they were converted to RGBA). Only what is left (alpha, palettes, RGB, 4:2:2 from the hardware...) is
  converted to RGBA by swscale. A frame given to swscale gets the transfer function and the primaries of its
  source first: it would convert HDR its own way otherwise.
- HDR (PQ: HDR10, and the base layer of Dolby Vision) is drawn for a display that isn't: the image of such a
  frame is drawn with a color filter (`Graphics::VideoFrameColorFilter()`, a runtime effect of Skia, so on the
  GPU) that brings what is brighter than the display back in its range with the curve of BT.2390 (white is
  203 nits; the brightest of the file is what it says, `MaxCLL` or its mastering display, 1000 nits otherwise),
  converts BT.2020 to BT.709 and encodes with a gamma of 2.4: what a video that isn't HDR has. Without it
  the picture is gray and pale. `tests/jsunittest/AV/colors-pq.mp4` checks its numbers.
- A frame of the pool is "used" (`m_FrameUsed`, under `m_FramesLock`) from the time the decode thread picks it until
  the main thread has drawn or dropped it. The buffer of frames is only read under this lock, a flush included.
  Each display timer gets its `TimerItem`: all are known until they fire, so none outlives the video.
