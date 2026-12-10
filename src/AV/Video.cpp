/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Video.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <stdbool.h>
#include <math.h>
#include <pthread.h>

#include "RingBuffer.h"

extern "C" {
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

#ifdef __APPLE__
#include <CoreVideo/CoreVideo.h>
#endif


using Nidium::Core::PthreadAutoLock;

namespace Nidium {
namespace AV {

#undef DPRINT
#define DPRINT(...) (void)0

// XXX : Well, Video need a better interaction with Audio.
// There's a lot of little hack to work nicely with it.

Video::Video(ape_global *n)
    : m_TimerIdx(0), m_Net(n),
      m_AudioSource(NULL), m_FrameCbk(NULL), m_FrameCbkArg(NULL),
      m_Shutdown(false), m_FrameTimer(0),
      m_LastPts(0), m_VideoClock(0.0f), m_AudioClock(0.0f), m_LastDelay(0),
      m_Playing(false), m_Stopped(false), m_Width(0), m_Height(0),
      m_SwsCtx(NULL), m_CodecCtx(NULL), m_VideoStream(-1), m_AudioStream(-1),
      m_rBuff(NULL), m_AvioBuffer(NULL), m_FramesIdx(0),
      m_DecodedFrame(NULL), m_Reader(NULL),
      m_Audio(NULL), m_Buffering(false), m_ThreadCreated(false),
      m_DoSetSize(false), m_NewWidth(0),
      m_NewHeight(0), m_NoDisplay(false), m_InDisplay(false)
{
    NIDIUM_PTHREAD_VAR_INIT(&m_BufferCond);
    NIDIUM_PTHREAD_VAR_INIT(&m_NotInDisplay);

    pthread_mutex_init(&m_AudioLock, NULL);
    pthread_mutex_init(&m_FramesLock, NULL);

    pthread_mutexattr_t mta;
    pthread_mutexattr_init(&mta);
    pthread_mutexattr_settype(&mta, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&m_DecodeThreadLock, &mta);

    m_AudioQueue = new PacketQueue();
    m_VideoQueue = new PacketQueue();

    m_DoSemek   = false;
    m_Seeking   = false;
    m_SeekFlags = 0;

    for (int i = 0; i < NIDIUM_VIDEO_BUFFER_SAMPLES; i++) {
        m_Timers[i]        = new TimerItem();
        m_Timers[i]->video = this;
    }

    for (int i = 0; i < NIDIUM_VIDEO_FRAME_POOL; i++) {
        m_Frames[i] = NULL;
    }
}

// {{{ Open
#define RETURN_WITH_ERROR(err)                       \
    this->sendEvent(SOURCE_EVENT_ERROR, err, false); \
    this->closeInternal(true);                       \
    return err;

int Video::open(void *buffer, int size)
{
    if (m_Container) {
        this->closeInternal(true);
    }

    if (!(m_AvioBuffer = static_cast<unsigned char *>(av_malloc(
              NIDIUM_AVIO_BUFFER_SIZE + AV_INPUT_BUFFER_PADDING_SIZE)))) {
        RETURN_WITH_ERROR(ERR_OOM);
    }

    m_Reader    = new AVBufferReader((uint8_t *)buffer, size);
    m_Container = avformat_alloc_context();
    if (!m_Container || !m_Reader) {
        RETURN_WITH_ERROR(ERR_OOM);
    }

    m_Container->pb
        = avio_alloc_context(m_AvioBuffer, NIDIUM_AVIO_BUFFER_SIZE, 0, m_Reader,
                             AVBufferReader::read, NULL, AVBufferReader::seek);
    if (!m_Container->pb) {
        av_freep(&m_AvioBuffer);
        RETURN_WITH_ERROR(ERR_OOM);
    }

    m_IOContext = m_Container->pb;

    this->openInit();

    if (pthread_create(&m_ThreadDecode, NULL, Video::decode, this) != 0) {
        RETURN_WITH_ERROR(ERR_INTERNAL);
    }
    m_ThreadCreated = true;
    NIDIUM_PTHREAD_SIGNAL(&m_BufferCond);

    return 0;
}

int Video::open(const char *src)
{
    DPRINT("Open %s\n", src);
    if (m_Container != NULL) {
        this->closeInternal(true);
    }

    m_Container = avformat_alloc_context();
    if (!m_Container) {
        RETURN_WITH_ERROR(ERR_OOM);
    }

    Core::Path p = Core::Path(src);
    if (!p.path()) {
        /* Outside of what the application is allowed to read */
        RETURN_WITH_ERROR(ERR_FAILED_OPEN);
    }

    m_Filename = strdup(p.path());

    this->openInit();

    if (pthread_create(&m_ThreadDecode, NULL, Video::decode, this) != 0) {
        RETURN_WITH_ERROR(ERR_INTERNAL);
    }

    m_ThreadCreated = true;

    return 0;
}
#undef RETURN_WITH_ERROR

int Video::openInit()
{
    DPRINT("openInit()\n");
    m_SourceDoOpen = true;
    NIDIUM_PTHREAD_SIGNAL(&m_BufferCond);
    return 0;
}

int Video::openInitInternal()
{
    DPRINT("openInitInternal");
    // FFmpeg stuff
    const AVCodec *codec;
    AVStream *stream;


    int ret
        = avformat_open_input(&m_Container, m_Filename, NULL, NULL);

    if (ret != 0) {
        char error[1024];
        av_strerror(ret, error, 1024);
        DPRINT("Couldn't open file : %s\n", error);
        return ERR_FAILED_OPEN;
    }

    PthreadAutoLock lock(&AVSource::m_FfmpegLock);
    if (avformat_find_stream_info(m_Container, NULL) < 0) {
        DPRINT("Couldn't find stream information\n");
        return ERR_NO_INFORMATION;
    }


    for (unsigned int i = 0; i < m_Container->nb_streams; i++) {
        if (m_Container->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO
            && m_VideoStream == -1) {
            m_VideoStream = i;
        } else if (m_Container->streams[i]->codecpar->codec_type
                       == AVMEDIA_TYPE_AUDIO
                   && m_AudioStream == -1) {
            m_AudioStream = i;
        }
    }

    if (m_VideoStream == -1) {
        return ERR_NO_VIDEO;
    }

    stream = m_Container->streams[m_VideoStream];

    codec = avcodec_find_decoder(stream->codecpar->codec_id);
    //codec = avcodec_find_decoder_by_name ("h264_mediacodec");
    if (!codec) {
        DPRINT("Codec not found");
        return ERR_NO_CODEC;
    }

    /*
        The context of the decoder belongs to the video,
        it's released by Video::closeFFMpeg()
    */
    m_CodecCtx = avcodec_alloc_context3(codec);
    if (!m_CodecCtx
        || avcodec_parameters_to_context(m_CodecCtx, stream->codecpar) < 0) {
        avcodec_free_context(&m_CodecCtx);
        return ERR_NO_CODEC;
    }

    m_CodecCtx->pkt_timebase = stream->time_base;

    /*
        When it's decoded by the CPU : by several cores, more of them for the
        big frames (2 threads up to 720p, 4 for 1080p, 10 for 4K). Each
        thread keeps frames of its own, as many as there are cores would
        use hundreds of MB for nothing.
    */
    int64_t pixels = (int64_t)m_CodecCtx->width * m_CodecCtx->height;
    int threads    = 1 + (int)((pixels + 1280 * 720 - 1) / (1280 * 720));
    int cores      = (int)sysconf(_SC_NPROCESSORS_ONLN);

    m_CodecCtx->thread_count = nidium_max(1, nidium_min(nidium_min(threads, cores), 16));
    m_CodecCtx->thread_type  = FF_THREAD_FRAME | FF_THREAD_SLICE;

    this->setupHardwareDecoding(codec);

    if (avcodec_open2(m_CodecCtx, codec, NULL) < 0) {
        DPRINT("Could not find or open the needed codec\n");
        avcodec_free_context(&m_CodecCtx);
        return ERR_NO_CODEC;
    }

    // AV stuff
    m_LastDelay = 40e-3; // 40ms, default delay between frames a 30fps

    // Ringbuffer that hold reference to decoded frames
    m_rBuff = new RingBuffer(sizeof(Video::Frame), NIDIUM_VIDEO_BUFFER_SAMPLES);

    if (!m_rBuff->valid()) {
        DPRINT("Failed to alloc buffer\n");
        return ERR_OOM;
    }

    int err;
    if ((err = this->setSizeInternal()) < 0) {
        return err;
    }

    m_Opened = true;

    if (m_PlayWhenReady) {
        this->play();
    }

    this->sendEvent(SOURCE_EVENT_READY, 0, false);

    return 0;
}
#undef RETURN_WITH_ERROR
// }}}

void Video::frameCallback(VideoCallback cbk, void *arg)
{
    m_FrameCbk    = cbk;
    m_FrameCbkArg = arg;
}

void Video::play()
{
    if (m_Playing) {
        return;
    }

    if (!m_Opened) {
        m_PlayWhenReady = true;
        return;
    }

    m_Playing       = true;
    m_PlayWhenReady = false;
    m_FrameTimer    = 0;

    bool haveTimer = false;
    for (int i = 0; i < NIDIUM_VIDEO_BUFFER_SAMPLES; i++) {
        if (m_Timers[i]->id == -1 && m_Timers[i]->delay != -1) {
            haveTimer       = true;
            m_Timers[i]->id = this->addTimer(m_Timers[i]);
        }
    }

    if (!haveTimer) {
        this->scheduleDisplay(1);
    }

    this->sendEvent(SOURCE_EVENT_PLAY, 0, false);
}

void Video::pause()
{
    m_Playing = false;

    this->clearTimers(true);

    if (m_AudioSource != NULL) {
        m_AudioSource->pause();
    }

    this->sendEvent(SOURCE_EVENT_PAUSE, 0, false);
}

void Video::close()
{
    m_Playing    = false;
    m_VideoClock = 0;
    m_LastDelay  = 40e-3;
    m_Error      = 0;

    this->closeInternal(true);
}

void Video::stop()
{
    m_Playing    = false;
    m_VideoClock = 0;
    m_LastDelay  = 40e-3;
    m_Error      = 0;

    if (m_AudioSource != NULL) {
        m_AudioSource->stop();
    }

    this->seek(0);

    this->flushBuffers();
    this->clearTimers(true);

    NIDIUM_PTHREAD_SIGNAL(&m_BufferCond);

    this->sendEvent(SOURCE_EVENT_STOP, 0, false);
}

double Video::getClock()
{
    return m_LastPts;
}

// {{{ Seek
void Video::seek(double time, uint32_t flags)
{
    DPRINT("Seek called\n");
    if (!m_Opened || m_DoSemek) {
        DPRINT("not seeking cause already seeking\n");
        return;
    }

    m_DoSeekTime = time < 0 ? 0 : time;
    m_SeekSerial++;
    m_DoSemek    = true;
    m_SeekFlags  = flags;

    /*
        Its sound stops until the picture of that time is displayed : a
        source that plays and has nothing to give keeps the whole graph
        waiting, and with it every other sound.
    */
    if (m_AudioSource != NULL) {
        m_AudioSource->pause();
    }

    this->clearTimers(true);
    this->flushBuffers();

    NIDIUM_PTHREAD_SIGNAL(&m_BufferCond);

    this->scheduleDisplay(1, true);
}

/* How far ahead of what was decoded a time is reached by decoding, without looking for a keyframe */
#define SEEK_FORWARD 1.0

/*
    The decode thread goes to |time| : the picture that is on screen at that
    time (the last one that starts before it) is the next one given to
    display(), and the sound goes on from there.

    The file is read from the keyframe before |time| (the only place a
    decoder can start from), and the pictures before the one asked are
    decoded and left out. A time shortly after what was decoded is reached
    from there, the same way. After the last picture of the file, it's the
    last one that is given.
*/
void Video::seekInternal(double time)
{
    AVStream *stream = m_Container->streams[m_VideoStream];
    bool keyframe    = (m_SeekFlags & NIDIUM_VIDEO_SEEK_KEYFRAME) != 0;
    bool previous    = (m_SeekFlags & NIDIUM_VIDEO_SEEK_PREVIOUS) != 0;
    double duration  = this->getDuration();

    // The frames decoded from now on belong to this seek
    m_DecodeSerial = m_SeekSerial;

    if (duration > 0 && time > duration) {
        time = duration;
    }

    bool forward = !keyframe && !previous && m_Error == 0 && !m_Eof
                   && m_DecodedPts >= 0 && time > m_DecodedPts
                   && time - m_DecodedPts < SEEK_FORWARD;

    if (!forward) {
        int64_t ts = llrint(time / av_q2d(stream->time_base));

        if (previous && ts > 0) {
            /* The picture before the one of this time */
            ts--;
        }

        /* The keyframe before, or the first one of a file that starts later */
        if (avformat_seek_file(m_Container, m_VideoStream, INT64_MIN, ts, ts, 0) < 0
            && avformat_seek_file(m_Container, m_VideoStream, ts, ts, INT64_MAX, 0) < 0) {
            this->sendEvent(SOURCE_EVENT_ERROR, ERR_SEEKING, true);
            return;
        }

        this->clearVideoQueue();
        avcodec_flush_buffers(m_CodecCtx);

        m_Draining   = false;
        m_Error      = 0;
        m_Eof        = false;
        m_DecodedPts = -1;
    }

    {
        /* The main thread can release the audio source at any time */
        PthreadAutoLock lock(&m_AudioLock);

        if (forward) {
            this->dropAudioBefore(time);
        } else {
            this->clearAudioQueue();
        }

        if (m_AudioSource != NULL) {
            m_AudioSource->restart();
        }
    }

    /* The last picture that was left out : the one to show when the file ends before |time| */
    AVFrame *before = m_SkippedFrame;
    bool found      = false;

    av_frame_unref(before);

    while (!found) {
        int ret = this->decodeNextFrame();

        if (ret == 0) {
            /* Sound that would be over at |time| isn't kept */
            if (this->readPacket(keyframe ? -1 : time) < 0 && m_Error != AVERROR_EOF) {
                break;
            }
            continue;
        }

        if (ret < 0) {
            /* The end of the file */
            if (before->buf[0] || before->data[0]) {
                found = this->processFrame(before);
            }
            break;
        }

        double pts  = this->getPts(m_DecodedFrame);
        double span = this->frameDuration(m_DecodedFrame);

        m_DecodedPts = pts;

        if (previous) {
            /* The one before the first that isn't before |time| */
            if (pts >= time - span * 0.01) {
                found = this->processFrame(before->buf[0] ? before : m_DecodedFrame);
                break;
            }
        } else if (keyframe || pts + span > time + span * 0.01) {
            found = this->processFrame(m_DecodedFrame);
            break;
        }

        av_frame_unref(before);
        av_frame_move_ref(before, m_DecodedFrame);
    }

    av_frame_unref(before);

    m_FrameTimer = 0; // frameTimer will be init at next display
    m_LastPts    = time;
    m_DoSemek    = false;

    this->processVideo();
    NIDIUM_PTHREAD_SIGNAL(&m_BufferCond);
}
#undef SEEK_FORWARD
/// }}}

// {{{ Frame
void Video::nextFrame()
{
    if (m_Playing || !m_Opened) {
        return;
    }
    this->scheduleDisplay(1, true);
}

void Video::prevFrame()
{
    if (m_Playing || !m_Opened) {
        return;
    }
    this->seek(this->getClock(), NIDIUM_VIDEO_SEEK_PREVIOUS);
}

void Video::frameAt(double time, bool keyframe)
{
    if (m_Playing || !m_Opened) {
        return;
    }

    this->seek(time, keyframe ? NIDIUM_VIDEO_SEEK_KEYFRAME : 0);
}
// }}}

VideoAudioSource *Video::getAudioNode(Audio *audio)
{

    if (m_AudioSource) {
        return m_AudioSource;
    }

    m_Audio = audio;

    /* The decode thread uses the source and the queue of audio packets */
    PthreadAutoLock decodeLock(&m_DecodeThreadLock);

    if (m_AudioStream != -1 && audio) {
        m_AudioSource = new VideoAudioSource(2, this, true);
        audio->addSource(m_AudioSource, true);
        m_AudioSource->m_AudioStream = m_AudioStream;
        m_AudioSource->m_Container = m_Container;
        m_AudioSource->setEventTarget(Core::Messages::Handle()); // No events
        if (0 != m_AudioSource->initInternal()) {
            this->sendEvent(SOURCE_EVENT_ERROR, ERR_INIT_VIDEO_AUDIO, false);
            delete m_AudioSource;
            m_AudioSource = NULL;
        }

        if (this->getClock() > 0) {
            this->clearAudioQueue();
        } else if (m_Playing && m_AudioSource) {
            m_AudioSource->play();
        }
    }
    return m_AudioSource;
}

int Video::display(void *custom)
{
    TimerItem *item = static_cast<TimerItem *>(custom);

    // The timer is over
    item->id    = -1;
    item->delay = -1;

    item->video->displayFrame();

    return 0;
}

void Video::displayFrame()
{
    Video *v = this;

    if (!v->m_Opened || !v->m_rBuff) {
        // Closed since the timer was created
        return;
    }

    // Set pthread cond to false, so
    // setSize will always wait for the signal
    v->m_NotInDisplayCond = false;

    v->m_InDisplay = true;

    DPRINT("[DISPLAY] %d\n", v->m_NoDisplay);

    if (v->m_NoDisplay) {
        // Frames are going to be resized.
        // Don't do anything
        v->scheduleDisplay(1, true);
        v->m_InDisplay = false;
        NIDIUM_PTHREAD_SIGNAL(&v->m_NotInDisplay);
        return;
    }

    // Read frame from ring buffer, dropping those decoded before the last seek
    Frame frame;
    bool haveFrame = false;

    {
        PthreadAutoLock lock(&v->m_FramesLock);

        while (!haveFrame && static_cast<long>(v->m_rBuff->readAvailable()) > 0) {
            v->m_rBuff->read((void *)&frame, 1);
            haveFrame = (frame.serial == v->m_SeekSerial);

            if (!haveFrame) {
                v->m_FrameUsed[frame.index] = false;
            }
        }
    }

    if (!haveFrame) {
        if (!v->m_Buffering && !v->m_Seeking) {
            NIDIUM_PTHREAD_SIGNAL(&v->m_BufferCond);
        }
        if (v->m_Eof) {
            DPRINT("No frame, eof reached\n");
            v->sendEvent(SOURCE_EVENT_EOF, 0, false);
        } else {
            DPRINT("No frame, try again in 20ms\n");
            v->scheduleDisplay(1, true);
        }

        v->m_InDisplay = false;
        NIDIUM_PTHREAD_SIGNAL(&v->m_NotInDisplay);

        return;
    }

    double pts  = frame.pts;
    double diff = 0;
    double delay, actualDelay;

    if (v->m_FrameTimer == 0) {
        v->m_FrameTimer = (av_gettime() / 1000.0);
        /* Not for the picture a paused video shows after a seek */
        if (v->m_AudioSource != NULL && v->m_Playing) {
            v->m_AudioSource->play();
        }
    }

    delay = pts - v->m_LastPts;
    DPRINT("DELAY=%f\n", delay);
    if (delay <= 0 || delay >= 1.0) {
        DPRINT("USING LAST DELAY %f\n", v->m_LastDelay);
        // Incorrect delay, use previous one
        delay = v->m_LastDelay;
    }

    v->m_LastDelay = delay;
    v->m_LastPts   = pts;

    if (v->m_AudioSource != NULL && v->m_AudioSource->m_IsConnected) {
        diff = pts - v->m_AudioSource->getClock();

        DPRINT("Clocks audio=%f / video=%f / diff = %f\n",
               v->m_AudioSource->getClock(), pts, diff);

        if (diff > NIDIUM_VIDEO_AUDIO_SYNC_THRESHOLD
            && v->m_AudioSource->avail() > 0) {
            // Diff is too big an will be noticed
            // Let's drop some audio sample
            DPRINT("Dropping audio before=%f ", diff);
            diff -= v->m_AudioSource->drop(diff);
            DPRINT("after=%f sec)\n", diff);
        } else {
            double syncThreshold;

            syncThreshold = (delay >= NIDIUM_VIDEO_SYNC_THRESHOLD)
                                ? delay
                                : NIDIUM_VIDEO_SYNC_THRESHOLD;

            if (fabs(diff) < NIDIUM_VIDEO_NOSYNC_THRESHOLD) {
                if (diff <= -syncThreshold) {
                    DPRINT(" (diff < syncThreshold) ");
                    delay = 0;
                } else if (diff >= syncThreshold) {
                    DPRINT(" (diff > syncThreshold) ");
                    delay = 2 * delay;
                }
            }
            DPRINT(" | after  %f\n", delay);
        }
    }

    DPRINT("frameTimer=%f delay=%f videoClock=%f\n", v->m_FrameTimer, delay,
           pts);
    if (delay < 0) delay = 0;
    v->m_FrameTimer += delay * 1000;
    actualDelay = (v->m_FrameTimer - (av_gettime() / 1000.0)) / 1000;

    DPRINT("Using delay %f diff=%f delay=%f\n", actualDelay, diff, delay);

    if (v->m_Playing) {
        if (actualDelay <= NIDIUM_VIDEO_SYNC_THRESHOLD && diff <= 0) {
            DPRINT("Droping video frame\n");
            v->m_DroppedFrames++;
            v->releaseFrame(frame.index);
            v->displayFrame();
            v->m_InDisplay = false;
            NIDIUM_PTHREAD_SIGNAL(&v->m_NotInDisplay);
            return;
        } else {
            DPRINT("Next display in %d\n", (int)(actualDelay * 1000));
            v->scheduleDisplay(((int)(actualDelay * 1000)));
        }
    }

    if (actualDelay > NIDIUM_VIDEO_SYNC_THRESHOLD || diff > 0
        || !v->m_Playing) {
        // If not playing, we can be here because user seeked
        // while the video is paused, so send the frame anyway

        // Call the frame callback
        if (v->m_FrameCbk != NULL) {
            v->m_FrameCbk(v->m_Frames[frame.index], v->m_FrameCbkArg);
        }
        v->m_ShownFrames++;
    }

    /* The decode thread can now decode another picture in it */
    v->releaseFrame(frame.index);

    if (v->m_Playing) {
        NIDIUM_PTHREAD_SIGNAL(&v->m_BufferCond);
    }

    v->m_InDisplay = false;
    NIDIUM_PTHREAD_SIGNAL(&v->m_NotInDisplay);
}

int Video::setSizeInternal()
{
    m_NoDisplay = true;

    if (m_InDisplay) {
        NIDIUM_PTHREAD_WAIT(&m_NotInDisplay);
    }

    int width  = m_NewWidth == 0 ? m_CodecCtx->width : m_NewWidth;
    int height = m_NewHeight == 0 ? m_CodecCtx->height : m_NewHeight;

    if (!m_DecodedFrame) {
        // First call to setSizeInternal, init frames
        bool allocated = true;

        m_DecodedFrame  = av_frame_alloc();
        m_TransferFrame = av_frame_alloc();
        m_SkippedFrame  = av_frame_alloc();

        for (int i = 0; i < NIDIUM_VIDEO_FRAME_POOL; i++) {
            m_Frames[i] = av_frame_alloc();
            allocated   = allocated && m_Frames[i];
        }

        if (!m_DecodedFrame || !m_TransferFrame || !m_SkippedFrame || !allocated) {
            DPRINT("Failed to alloc frame\n");
            m_NoDisplay = false;
            return ERR_OOM;
        }
    }

    m_Width  = width;
    m_Height = height;

    m_NoDisplay = false;
    return 0;
}

void Video::setSize(int width, int height)
{
    if (width == m_Width && height == m_Height && m_DecodedFrame) {
        return;
    }

    m_NewWidth  = width;
    m_NewHeight = height;

    m_DoSetSize = true;

    // NIDIUM_PTHREAD_SIGNAL(&this->bufferCond);
}

// {{{ Buffer
void Video::buffer()
{
    if (m_Error != 0) {
        DPRINT("=> Not buffering cause of error\n");
        return;
    }

    this->bufferInternal();
}


void Video::bufferInternal()
{
    DPRINT("hello buffer internal\n");
    AVPacket packet = {};

    bool loopCond = false;

    int needAudio = 0;
    int needVideo = 0;

    if (m_Playing) {
        {
            PthreadAutoLock lock(&m_AudioLock);

            if (m_AudioSource != NULL && m_AudioSource->m_IsConnected) {
                needAudio = NIDIUM_VIDEO_PACKET_BUFFER - m_AudioQueue->count;
            }
        }
        needVideo = NIDIUM_VIDEO_PACKET_BUFFER - m_VideoQueue->count;
    } else {
        needVideo = 1;
    }


    if (needAudio > 0 || needVideo > 0) {
        loopCond = true;
    }

    while (loopCond) {
        DPRINT("    => buffering loop needAudio=%d / needVideo=%d\n", needAudio,
               needVideo);
        int ret = this->readPacket(-1);

        // If a seek is asked while buffering. Return.
        if (m_DoSemek) {
            break;
        }

        // Got a read error. Return.
        if (ret < 0) {
            return;
        }

        if (ret == READ_VIDEO) {
            needVideo--;
        } else if (ret == READ_AUDIO) {
            needAudio--;
        }

        if ((needVideo <= 0 && needAudio <= 0) || m_Error != 0) {
            DPRINT("=> Bufffering loop finished\n");
            break;
        }
    }
}

/*
    Reads a packet of the file and puts it in its queue. Returns what it was
    (READ_VIDEO, READ_AUDIO, READ_NOTHING for what isn't kept), or -1 when
    nothing more can be read : the end of the file or an error, see m_Error.

    |audioFrom| : during a seek, the sound that is over at this time is left out.
*/
int Video::readPacket(double audioFrom)
{
    AVPacket packet = {};
    int ret         = av_read_frame(m_Container, &packet);

    if (ret < 0) {
        av_packet_unref(&packet);

        return this->readError(ret) != 0 ? -1 : READ_NOTHING;
    }

    if (packet.stream_index == m_VideoStream) {
        return this->addPacket(m_VideoQueue, &packet) ? READ_VIDEO : READ_NOTHING;
    }

    if (packet.stream_index == m_AudioStream) {
        /*
            The queue of audio packets and the source belong to this
            thread, but the main thread releases them when the audio
            node is destroyed (releaseAudioNode()).
        */
        PthreadAutoLock lock(&m_AudioLock);
        bool wanted = (m_AudioSource != NULL && m_AudioSource->m_IsConnected)
                      || this->getClock() == 0;

        if (wanted && audioFrom >= 0 && packet.pts != AV_NOPTS_VALUE) {
            double end = (packet.pts + packet.duration)
                         * av_q2d(m_Container->streams[m_AudioStream]->time_base);

            wanted = end > audioFrom;
        }

        if (wanted && this->addPacket(m_AudioQueue, &packet)) {
            return READ_AUDIO;
        }
    }

    av_packet_unref(&packet);

    return READ_NOTHING;
}

/* The sound of the queue that is over at |time| isn't played */
void Video::dropAudioBefore(double time)
{
    double base = av_q2d(m_Container->streams[m_AudioStream]->time_base);

    while (m_AudioQueue->head != NULL) {
        AVPacket *packet = &m_AudioQueue->head->curr;

        if (packet->pts == AV_NOPTS_VALUE || (packet->pts + packet->duration) * base > time) {
            break;
        }

        Packet *p = this->getPacket(m_AudioQueue);

        av_packet_unref(&p->curr);
        delete p;
    }
}
// }}}

void *Video::decode(void *args)
{
    Video *v = static_cast<Video *>(args);

    for (;;) {
        DPRINT("decode loop\n");
        v->lockDecodeThread();

        if (v->m_Shutdown) {
            v->unlockDecodeThread();
            break;
        }

        if (v->m_Opened) {
            DPRINT("opened buffering=%d\n", v->m_Buffering);
            if (!v->m_Buffering && !v->m_Seeking) {
                DPRINT("not buffering and seeking\n");
                if (v->m_DoSemek == true) {
                    DPRINT("seeking\n");
                    v->seekInternal(v->m_DoSeekTime);
                    v->m_DoSemek = false;
                    /* Another one can be asked from now on */
                    v->sendEvent(SOURCE_EVENT_SEEK, 0, true /* threaded */);
                    DPRINT("done seeking\n");
                } else {
                    DPRINT("buffering\n");
                    v->buffer();
                }
            }

            DPRINT("doSeek=%d seeking=%d\n", v->m_DoSemek, v->m_Seeking);
            if (!v->m_DoSemek) {
                DPRINT("processing\n");
                bool videoFailed = !v->processVideo();
                bool audioFailed = !v->processAudio();
#ifdef DEBUG_PRINT
                DPRINT("audioFailed=%d videoFailed=%d videoAvail=%ld\n", audioFailed,
                       videoFailed, static_cast<long>(v->m_rBuff->writeAvailable()));
#else
                (void)videoFailed;
                (void)audioFailed;
#endif
            }
        } else if (v->m_SourceDoOpen) {
            v->m_SourceDoOpen = false;
            int ret = v->openInitInternal();
            if (ret != 0) {
                v->sendEvent(SOURCE_EVENT_ERROR, ret, true /* threaded */);
                v->postMessage(v, AVSource::MSG_CLOSE);
            }
        }

        v->unlockDecodeThread();

        if (v->m_Shutdown) break;

        if (!v->m_DoSemek) {
            DPRINT("wait bufferCond, no work needed\n");
            NIDIUM_PTHREAD_WAIT(&v->m_BufferCond);
            DPRINT("Waked up from bufferCond!");
        }
    }

    v->m_Shutdown = false;

    return NULL;
}

void Video::releaseAudioNode(bool del)
{
    if (!m_AudioSource) return;

    PthreadAutoLock lock(&m_AudioLock);

    this->clearAudioQueue();

    if (del) {
        delete m_AudioSource;
    }

    m_Audio = NULL;
    m_AudioSource = NULL;
}


// {{{ process
bool Video::processAudio()
{
    PthreadAutoLock lock(&m_AudioLock);
    DPRINT("processing audio\n");

    if (m_AudioSource == NULL) {
        return false;
    }

    if (!m_AudioSource->m_IsConnected) {
        return false;
    }

    while (m_AudioSource->work()) {
    }

    // TODO : We should wakup the thread only
    // if source had processed data
    if (m_Audio->canWriteFrame()) {
        DPRINT("Wakeup thread\n");
        NIDIUM_PTHREAD_SIGNAL(&m_Audio->m_QueueHaveData);
    }

    return true;
}

bool Video::processVideo()
{
    DPRINT("process video\n");
    if (m_DoSetSize) {
        m_DoSetSize = false;
        int ret     = this->setSizeInternal();

        if (ret < 0) {
            return false;
        }
    }

    while (static_cast<long>(m_rBuff->writeAvailable()) > 0) {
        if (m_DoSemek) {
            // A seek is pending, these frames would be dropped
            break;
        }

        int ret = this->decodeNextFrame();

        if (ret <= 0) {
            if (ret < 0) {
                m_Eof = true;
            }
            return false;
        }

        m_DecodedPts = this->getPts(m_DecodedFrame);

        this->processFrame(m_DecodedFrame);
    }

    return static_cast<long>(m_rBuff->writeAvailable()) != 0;
}

/*
    The next picture of the file, in m_DecodedFrame : 1 when it's there, 0
    when the packets that were read give none, -1 after the last one.
*/
int Video::decodeNextFrame()
{
    for (;;) {
        Packet *p = this->getPacket(m_VideoQueue);

        if (p == NULL) {
            if (m_Error != AVERROR_EOF) {
                return 0;
            }

            /*
                End of the file : the decoder still holds the last
                frames (the ones it had to reorder).
            */
            if (!m_Draining) {
                m_Draining = true;
                avcodec_send_packet(m_CodecCtx, nullptr);
            }

            return avcodec_receive_frame(m_CodecCtx, m_DecodedFrame) == 0 ? 1 : -1;
        }

        AVPacket packet = p->curr;
        int gotFrame    = this->decodePacket(&packet, m_DecodedFrame);

        delete p;
        av_packet_unref(&packet);

        if (gotFrame) {
            return 1;
        }
    }
}

/* How long a picture stays, in seconds */
double Video::frameDuration(const AVFrame *frame)
{
    AVStream *stream = m_Container->streams[m_VideoStream];

    if (frame && frame->duration > 0) {
        return frame->duration * av_q2d(stream->time_base);
    }

    AVRational rate = av_guess_frame_rate(m_Container, stream, nullptr);

    if (rate.num > 0 && rate.den > 0) {
        return static_cast<double>(rate.den) / rate.num;
    }

    return 40e-3;
}

/*
    Decode a packet. Returns 1 if |frame| has been filled : the decoder
    gives at most one frame per packet, sometimes with a delay.
*/
int Video::decodePacket(AVPacket *packet, AVFrame *frame)
{
    int ret = avcodec_send_packet(m_CodecCtx, packet);

    if (ret == AVERROR(EAGAIN)) {
        /* A frame has to be read before the decoder accepts the packet */
        if (avcodec_receive_frame(m_CodecCtx, frame) != 0) {
            return 0;
        }

        avcodec_send_packet(m_CodecCtx, packet);

        return 1;
    }

    if (ret < 0 && ret != AVERROR_EOF) {
        return 0;
    }

    return avcodec_receive_frame(m_CodecCtx, frame) == 0;
}

/*
    A frame of VideoToolbox that can be drawn without leaving the GPU : an
    IOSurface with a plane of luma and one of chroma, 8 bits.
*/
static bool Video_IsDrawableHardwareFrame(const AVFrame *frame)
{
#ifdef __APPLE__
    if (frame->format != AV_PIX_FMT_VIDEOTOOLBOX || !frame->data[3]) {
        return false;
    }

    CVPixelBufferRef buffer = reinterpret_cast<CVPixelBufferRef>(frame->data[3]);

    if (!CVPixelBufferGetIOSurface(buffer)) {
        return false;
    }

    switch (CVPixelBufferGetPixelFormatType(buffer)) {
        case kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange:
        case kCVPixelFormatType_420YpCbCr8BiPlanarFullRange:
            return true;
        default:
            return false;
    }
#else
    return false;
#endif
}

/*
    Queue a decoded frame for Video::display() (main thread).

    The frame of the pool only takes a reference to the buffers of the decoder
    when they can be drawn as they are (the conversion to RGB is then done by
    the GPU) : a frame in one of the formats of IsDrawableFormat(), or one
    decoded by the hardware, which then never leaves the GPU. The other
    frames of the hardware are first copied to memory.
*/
bool Video::processFrame(AVFrame *avFrame)
{
    DPRINT("Processing video frame\n");
    Frame frame;
    const AVFrame *src = avFrame;
    bool ok;

    frame.index  = this->acquireFrame();
    frame.pts    = this->getPts(avFrame);
    frame.serial = m_DecodeSerial;

    if (frame.index < 0) {
        return false;
    }

    AVFrame *dst = m_Frames[frame.index];

    /* What it held was displayed or dropped */
    av_frame_unref(dst);

    if (Video_IsDrawableHardwareFrame(avFrame)) {
        ok = av_frame_ref(dst, avFrame) == 0;
    } else {
        if (avFrame->hw_frames_ctx) {
            av_frame_unref(m_TransferFrame);

            ok = av_hwframe_transfer_data(m_TransferFrame, avFrame, 0) == 0
                 && av_frame_copy_props(m_TransferFrame, avFrame) == 0;

            src = m_TransferFrame;
        } else {
            ok = true;
        }

        if (ok && !src->data[0]) {
            ok = false;
        }

        if (!ok) {
            /* Nothing to draw */
        } else if (Video::IsDrawableFormat(src->format) && src->linesize[0] > 0) {
            if (src == m_TransferFrame) {
                av_frame_move_ref(dst, m_TransferFrame);
            } else {
                /* |avFrame| still belongs to the caller */
                ok = av_frame_ref(dst, src) == 0;
            }
        } else {
            ok = this->convertFrame(src, dst);
        }
    }

    if (!ok) {
        av_frame_unref(dst);
        this->releaseFrame(frame.index);

        return false;
    }

    // Write frame to rBuff, the frame will be consumed
    // later by Video::display() (UI Thread)
    if (m_rBuff->write(&frame, 1) != 1) {
        /* Full : the callers check that it isn't */
        this->releaseFrame(frame.index);

        return false;
    }

    return true;
}

/*
    A frame of the pool that is neither waiting in the buffer nor being
    displayed. There is always one : the buffer is smaller than the pool.
*/
int Video::acquireFrame()
{
    PthreadAutoLock lock(&m_FramesLock);

    for (int i = 0; i < NIDIUM_VIDEO_FRAME_POOL; i++) {
        int index = (m_FramesIdx + i) % NIDIUM_VIDEO_FRAME_POOL;

        if (!m_FrameUsed[index] && m_Frames[index]) {
            m_FrameUsed[index] = true;
            m_FramesIdx        = (index + 1) % NIDIUM_VIDEO_FRAME_POOL;

            return index;
        }
    }

    return -1;
}

void Video::releaseFrame(int index)
{
    PthreadAutoLock lock(&m_FramesLock);

    m_FrameUsed[index] = false;
}
// }}}

bool Video::IsDrawableFormat(int format)
{
    switch (format) {
        case AV_PIX_FMT_YUV420P:
        case AV_PIX_FMT_YUVJ420P:
        case AV_PIX_FMT_YUV422P:
        case AV_PIX_FMT_YUVJ422P:
        case AV_PIX_FMT_YUV444P:
        case AV_PIX_FMT_YUVJ444P:
        case AV_PIX_FMT_NV12:
        case AV_PIX_FMT_RGBA:
            return true;
        default:
            return false;
    }
}

/*
    The formats that aren't drawn as they are (more than 8 bits, alpha,
    palettes...) are converted to RGBA by the CPU, with the matrix and the
    range of the frame.
*/
bool Video::convertFrame(const AVFrame *src, AVFrame *dst)
{
    if (!m_SwsCtx && !(m_SwsCtx = sws_alloc_context())) {
        return false;
    }

    dst->format = AV_PIX_FMT_RGBA;
    dst->width  = src->width;
    dst->height = src->height;

    /* Allocates the buffer of |dst|, and follows the changes of format */
    return sws_scale_frame(m_SwsCtx, dst, src) >= 0;
}

#ifdef __APPLE__
static enum AVPixelFormat
Video_GetHardwareFormat(AVCodecContext *ctx, const enum AVPixelFormat *formats)
{
    for (const enum AVPixelFormat *format = formats;
         *format != AV_PIX_FMT_NONE; format++) {
        if (*format == AV_PIX_FMT_VIDEOTOOLBOX) {
            return *format;
        }
    }

    /* The hardware can't decode this stream */
    return avcodec_default_get_format(ctx, formats);
}
#endif

/*
    Let VideoToolbox decode what it can (H.264, HEVC...) : libavcodec goes
    back to the CPU by itself when it can't. NIDIUM_NO_HW_DECODING=1
    disables it.
*/
void Video::setupHardwareDecoding(const AVCodec *codec)
{
#ifdef __APPLE__
    if (getenv("NIDIUM_NO_HW_DECODING")) {
        return;
    }

    for (int i = 0;; i++) {
        const AVCodecHWConfig *config = avcodec_get_hw_config(codec, i);

        if (!config) {
            return;
        }

        if ((config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX)
            && config->device_type == AV_HWDEVICE_TYPE_VIDEOTOOLBOX) {
            break;
        }
    }

    AVBufferRef *device = nullptr;

    if (av_hwdevice_ctx_create(&device, AV_HWDEVICE_TYPE_VIDEOTOOLBOX, nullptr,
                               nullptr, 0) < 0) {
        return;
    }

    /* Released with the context */
    m_CodecCtx->hw_device_ctx = device;
    m_CodecCtx->get_format    = Video_GetHardwareFormat;
#endif
}

int64_t Video::syncVideo(int64_t pts)
{
    double frameDelay;

    if (pts != 0 && pts != AV_NOPTS_VALUE) {
        m_VideoClock = pts;
    } else {
        pts = m_VideoClock;
    }

    frameDelay = av_q2d(m_Container->streams[m_VideoStream]->time_base);
    frameDelay += m_DecodedFrame->repeat_pict * (frameDelay);
    m_VideoClock += frameDelay;

    return pts;
}

double Video::getPts(AVFrame *frame)
{
    uint64_t pts = frame->best_effort_timestamp;

    return this->syncVideo(pts)
           * av_q2d(m_Container->streams[m_VideoStream]->time_base);
}

double Video::getPts(AVPacket *packet)
{
    double pts;

    if (packet->pts != AV_NOPTS_VALUE) {
        pts = packet->pts;
    } else if (packet->dts != AV_NOPTS_VALUE) {
        pts = packet->dts;
    } else {
        pts = 0;
    }

    return this->syncVideo(pts)
           * av_q2d(m_Container->streams[m_VideoStream]->time_base);
}

void Video::scheduleDisplay(int delay)
{
    this->scheduleDisplay(delay, false);
}

void Video::scheduleDisplay(int delay, bool force)
{
    if (!m_Opened) {
        return;
    }

    /* An item that isn't waiting for anything */
    TimerItem *item = nullptr;

    for (int i = 0; i < NIDIUM_VIDEO_BUFFER_SAMPLES && !item; i++) {
        TimerItem *cur = m_Timers[(m_TimerIdx + i) % NIDIUM_VIDEO_BUFFER_SAMPLES];

        if (cur->id == -1 && cur->delay == -1) {
            item = cur;
        }
    }

    if (!item) {
        /* All are waiting : one more display wouldn't show anything else */
        return;
    }

    m_TimerIdx = (m_TimerIdx + 1) % NIDIUM_VIDEO_BUFFER_SAMPLES;

    item->delay = delay;

    DPRINT("scheduleDisplay in %d\n", delay);

    if (m_Playing || force) {
        item->id = this->addTimer(item);
    }
}

int Video::addTimer(TimerItem *item)
{
    /* XXX timer is protected by default and will not be cleared upon refresh.
        Is that the desired behaviour ? */
    return APE_timer_getid(
        APE_timer_create(m_Net, item->delay, Video::display, item));
}

bool Video::addPacket(PacketQueue *queue, AVPacket *packet)
{
    Packet *pkt = new Packet();
    if (packet->buf) {
        pkt->curr = *packet;
    } else {
        /* The queue outlives the buffer of the demuxer */
        AVPacket *dst = av_packet_clone(packet);
        if (!dst) {
            delete pkt;
            return false;
        }
        av_packet_move_ref(&pkt->curr, dst);
        av_packet_free(&dst);
    }

    if (!queue->tail) {
        queue->head = pkt;
    } else {
        queue->tail->next = pkt;
    }

    queue->tail = pkt;
    queue->count++;

    return true;
}

Video::Packet *Video::getPacket(PacketQueue *queue)
{
    if (queue->count == 0 || queue->head == NULL) {
        return NULL;
    }

    Packet *pkt = queue->head;

    queue->head = pkt->next;

    if (!queue->head) {
        queue->tail = NULL;
    }

    if (pkt != NULL) {
        queue->count--;
    }

    return pkt;
}

void Video::clearTimers(bool reset)
{
    for (int i = 0; i < NIDIUM_VIDEO_BUFFER_SAMPLES; i++) {
        if (m_Timers[i]->id != -1) {
            APE_timer_clearbyid(m_Net, m_Timers[i]->id, 1);
        }
        if (reset) {
            m_Timers[i]->id    = -1;
            m_Timers[i]->delay = -1;
        } else {
            delete m_Timers[i];
            m_Timers[i] = NULL;
        }
    }
}

void Video::clearAudioQueue()
{
    /*
    if (this->freePacket != NULL) {
        if (this->audioSource != NULL) {
            this->audioSource->packetConsumed = true;
        }
        av_packet_unref(&this->freePacket->curr);
        delete this->freePacket;
        this->freePacket = NULL;
    }
    */

    Packet *pkt = m_AudioQueue->head;
    Packet *next;
    while (pkt != NULL) {
        next = pkt->next;
        av_packet_unref(&pkt->curr);
        delete pkt;
        pkt = next;
    }
    m_AudioQueue->head  = NULL;
    m_AudioQueue->tail  = NULL;
    m_AudioQueue->count = 0;
}

void Video::clearVideoQueue()
{
    Packet *pkt = m_VideoQueue->head;
    Packet *next;
    while (pkt != NULL) {
        next = pkt->next;
        av_packet_unref(&pkt->curr);
        delete pkt;
        pkt = next;
    }
    m_VideoQueue->head  = NULL;
    m_VideoQueue->tail  = NULL;
    m_VideoQueue->count = 0;
}

void Video::flushBuffers()
{
    if (m_rBuff == NULL) return;

    /*
        Read rather than reset : the frames go back to the pool, and
        Video::display() can be reading it from the main thread.
    */
    PthreadAutoLock lock(&m_FramesLock);
    Frame frame;

    while (static_cast<long>(m_rBuff->readAvailable()) > 0) {
        m_rBuff->read((void *)&frame, 1);
        m_FrameUsed[frame.index] = false;
    }
}

void Video::lockDecodeThread()
{
    pthread_mutex_lock(&m_DecodeThreadLock);
}

void Video::unlockDecodeThread()
{
    pthread_mutex_unlock(&m_DecodeThreadLock);
}

void Video::closeFFMpeg()
{
    if (m_Opened) {
        PthreadAutoLock lock(&AVSource::m_FfmpegLock);
        avcodec_free_context(&m_CodecCtx);
        avformat_close_input(&m_Container);
    } else {
        avcodec_free_context(&m_CodecCtx);

        if (m_Container) {
            avformat_free_context(m_Container);
        }
    }

    /* Only set when the video is read from memory */
    this->freeIOContext();
}

void Video::closeInternal(bool reset)
{
    this->clearTimers(reset);

    if (m_ThreadCreated) {
        this->lockDecodeThread();

        m_Shutdown = true;
        this->closeFFMpeg();

        this->unlockDecodeThread();

        NIDIUM_PTHREAD_SIGNAL(&m_BufferCond);
        pthread_join(m_ThreadDecode, NULL);
        m_ThreadCreated = false;

        m_Shutdown = false;
    } else {
        this->closeFFMpeg();
    }

    if (m_Reader) {
        delete m_Reader;
        m_Reader = NULL;
    }

    this->flushBuffers();

    for (int i = 0; i < NIDIUM_VIDEO_FRAME_POOL; i++) {
        av_frame_free(&m_Frames[i]);
        m_FrameUsed[i] = false;
    }

    m_FramesIdx = 0;

    this->clearAudioQueue();
    this->clearVideoQueue();

    if (!reset) {
        delete m_AudioQueue;
        delete m_VideoQueue;

        m_AudioQueue = NULL;
        m_VideoQueue = NULL;
    }

    delete m_rBuff;

    av_frame_free(&m_TransferFrame);
    av_frame_free(&m_SkippedFrame);
    av_frame_free(&m_DecodedFrame);

    sws_free_context(&m_SwsCtx);

    free(m_Filename);

    m_rBuff          = NULL;
    m_CodecCtx       = NULL;
    m_TransferFrame  = NULL;
    m_SkippedFrame   = NULL;
    m_DecodedFrame   = NULL;
    m_DecodedPts     = -1;
    m_SwsCtx         = NULL;
    m_Container      = NULL;
    m_Reader         = NULL;
    m_AvioBuffer     = NULL;
    m_Filename       = NULL;

    if (m_AudioSource != NULL) {
        delete m_AudioSource;
        m_AudioSource = NULL;
    }

    m_Opened        = false;
    m_Playing       = false;
    m_SourceDoOpen  = false;
    m_PlayWhenReady = false;
    m_Draining      = false;
}

Video::~Video()
{
    this->closeInternal(false);
}

/*
    The video went elsewhere in its file : what was being decoded is dropped
    (decode thread of the video, with its m_AudioLock).
*/
void VideoAudioSource::restart()
{
    avcodec_flush_buffers(m_CodecCtx);
    this->resetConverter();
    this->flushRing();
    this->resetFrames();

    if (!m_PacketConsumed) {
        /* A packet of before, that the decoder didn't take yet */
        av_packet_unref(m_TmpPacket);
        m_PacketConsumed = true;
    }

    m_FrameConsumed = true;
    m_Eof           = false;
    m_Error         = 0;
    m_Draining      = false;
    m_DoNotProcess  = false;
}

bool VideoAudioSource::buffer()
{
    if (m_Video->m_AudioQueue->count > 0) {
        if (m_FreePacket != NULL) {
            delete m_FreePacket;
            m_FreePacket = NULL;
            // Note : av_packet_unref is called by the audioSource
        }

        Video::Packet *p = m_Video->getPacket(m_Video->m_AudioQueue);
        m_TmpPacket      = &p->curr;
        m_FreePacket     = p;
        m_PacketConsumed = false;

        return true;
    } else {
        return false;
    }
}

} // namespace AV
} // namespace Nidium
