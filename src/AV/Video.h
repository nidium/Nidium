/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef av_video_h__
#define av_video_h__

#include <stdint.h>

#include <atomic>
#include <deque>
#include <vector>

#include <ape_netlib.h>

#include "Audio.h"
#include "AudioNode.h"

extern "C" {
#include <libavcodec/avcodec.h>
}

struct AVFormatContext;
struct AVCodecContext;
struct AVFrame;
struct AVCodec;
struct SwsContext;

namespace Nidium {
namespace AV {

#define NIDIUM_VIDEO_BUFFER_SAMPLES 16
#define NIDIUM_VIDEO_PACKET_BUFFER 64
/*
    The packets read in advance are 64 of each stream. A file can have long
    parts with one stream only (a sound that ends before the pictures), and
    reading until the other has its 64 would read all of it in memory : no
    more is read once a stream has this much waiting.
*/
#define NIDIUM_VIDEO_PACKET_BUFFER_MAX 512
#define NIDIUM_VIDEO_PACKET_BUFFER_BYTES (64 * 1024 * 1024)

#define NIDIUM_VIDEO_SEEK_KEYFRAME 0x1
#define NIDIUM_VIDEO_SEEK_PREVIOUS 0x2

/*
    The pool of the frames decoded in advance. It's bigger than their buffer :
    the main thread still draws a frame after taking it out, so there is
    always a free one for the decoder.
*/
#define NIDIUM_VIDEO_FRAME_POOL (NIDIUM_VIDEO_BUFFER_SAMPLES + 2)

/*
    |frame| is only valid during the call. It holds the buffers of the
    decoder, nothing was copied : either one of the formats of
    Video::IsDrawableFormat() (planar or biplanar YUV, 8 bits, or RGBA for
    everything that had to be converted), or AV_PIX_FMT_VIDEOTOOLBOX for a
    frame decoded by the hardware (a CVPixelBuffer backed by an IOSurface).
    Graphics::VideoFrameImage() draws them.
*/
typedef void (*VideoCallback)(AVFrame *frame, void *custom);

// {{{ Video
class VideoAudioSource;
class RingBuffer;
class Video : public AVSource
{
    friend class VideoAudioSource;

public:
    Video(ape_global *n);

    /*
        The GPU was lost, and there is another one (main thread) : every video
        that is open gets another decoder, and its picture is displayed again.
    */
    static void DeviceLost();

    /*
        The packets of a stream that wait for its decoder. A packet that is
        taken out belongs to who took it (av_packet_free()).
    */
    class PacketQueue
    {
    public:
        ~PacketQueue()
        {
            this->clear();
        }
        /* Takes what |packet| holds, which is left empty */
        bool push(AVPacket *packet);
        AVPacket *pop();
        AVPacket *front() const
        {
            return m_Packets.empty() ? nullptr : m_Packets.front();
        }
        void clear();
        int count() const
        {
            return static_cast<int>(m_Packets.size());
        }
        /* The size of what waits, in bytes */
        size_t bytes() const
        {
            return m_Bytes;
        }

    private:
        std::deque<AVPacket *> m_Packets;
        size_t m_Bytes = 0;
    };

    struct Frame
    {
        /* Index in m_Frames */
        int index;
        double pts;
        /* Value of m_SeekSerial when the frame was decoded */
        int serial;
        Frame() : index(0), pts(0), serial(0){};
    };

    PacketQueue m_AudioQueue;
    PacketQueue m_VideoQueue;
    /* What av_read_frame() fills (decode thread) */
    AVPacket *m_ReadPacket = nullptr;

    ape_global *m_Net;
    VideoAudioSource *m_AudioSource;

    VideoCallback m_FrameCbk;
    void *m_FrameCbkArg;

    /* Shared by the main thread and the one that decodes */
    std::atomic<bool> m_Shutdown;
    /* The time of the picture that is displayed, or of the seek that looks for one */
    std::atomic<double> m_LastPts;
    std::atomic<bool> m_Playing;
    std::atomic<bool> m_PlayWhenReady{ false };

    int m_Width;
    int m_Height;

    SwsContext *m_SwsCtx;
    AVCodecContext *m_CodecCtx;
    /* The one to go on with (changeDecoder()) */
    std::atomic<AVCodecContext *> m_NextCodecCtx{ nullptr };
    /* What it replaced : the main thread reads the size of m_CodecCtx, they last until the video is closed */
    std::vector<AVCodecContext *> m_OldCodecCtx;
    int m_VideoStream;
    int m_AudioStream;

    RingBuffer *m_rBuff;
    unsigned char *m_AvioBuffer;
    /*
        A frame of the pool refers to the buffers of the decoder (or holds
        the converted picture). It's "used" from the time the decode thread
        picks it until the main thread has displayed or dropped it, and only
        then picked again : m_FramesLock protects these flags, and the
        reads of the buffer of frames (the main thread displays, any thread
        can flush).
    */
    AVFrame *m_Frames[NIDIUM_VIDEO_FRAME_POOL];
    bool m_FrameUsed[NIDIUM_VIDEO_FRAME_POOL] = {};
    std::mutex m_FramesLock;
    int m_FramesIdx;
    /*
        A seek can be requested (main thread) while the decode thread is
        filling the frames buffer : every seek gets a serial, and the frames
        decoded for an older one are dropped instead of being displayed.
    */
    std::atomic<int> m_SeekSerial{ 0 };
    /*
        The pictures given to the callback, and the ones that weren't because
        their time had passed when they came : what tells if a video plays
        well without looking at it.
    */
    std::atomic<uint32_t> m_ShownFrames{ 0 };
    std::atomic<uint32_t> m_DroppedFrames{ 0 };
    int m_DecodeSerial = 0;
    AVFrame *m_DecodedFrame;
    /* Copy in memory of a frame decoded by the hardware */
    AVFrame *m_TransferFrame = nullptr;
    /* During a seek : the last picture that was before the time asked */
    AVFrame *m_SkippedFrame = nullptr;
    /* Time of the last picture the decoder gave (decode thread), -1 after a seek in the file */
    double m_DecodedPts = -1;
    char *m_Filename = nullptr;

    std::thread m_ThreadDecode;
    Core::Event m_BufferCond;

    void play();
    void pause();
    void stop();
    void close();
    int open(const char *src);
    int open(void *buffer, int size);
    int openInit();
    int openInitInternal();
    double getClock();
    void seek(double time)
    {
        this->seek(time, 0);
    }
    void seek(double time, uint32_t flags);

    void nextFrame();
    void prevFrame();
    void frameAt(double time, bool keyframe);

    void frameCallback(VideoCallback cbk, void *arg);
    /* The pixel formats (AVPixelFormat) given as they are to the callback */
    static bool IsDrawableFormat(int format);

    VideoAudioSource *getAudioNode(Audio *audio);
    static void *decode(void *args);
    static int display(void *custom);
    void displayFrame();
    void setSize(int width, int height);
    void releaseAudioNode(bool del = true);


    ~Video();

private:
    AVReader *m_Reader;
    Audio *m_Audio;
    bool m_ThreadCreated;
    std::mutex m_AudioLock;
    std::recursive_mutex m_DecodeThreadLock;

    int allocFrames();

    void closeInternal(bool reset);
    void seekInternal(double time);

    enum { READ_NOTHING = 0, READ_VIDEO, READ_AUDIO };
    int readPacket(double audioFrom);
    void dropAudioBefore(double time);
    int decodeNextFrame();
    double frameDuration(const AVFrame *frame);

    void buffer();
    void bufferInternal();

    bool processAudio();
    bool processVideo();
    bool processFrame(AVFrame *frame, double pts);
    int acquireFrame();
    void releaseFrame(int index);
    int decodePacket(AVPacket *packet, AVFrame *frame);
    bool convertFrame(const AVFrame *frame, AVFrame *dst);
    /* The decoder of the pictures, that wasn't given any. Null when there is none */
    AVCodecContext *openDecoder();
    void setupHardwareDecoding(AVCodecContext *context, const AVCodec *codec);
    /* Decode thread : from now on with the decoder deviceLost() made, if any */
    void changeDecoder();

    double getPts(const AVFrame *frame);

    /*
        Main thread. The one timer that calls displayFrame(), the clock
        pictures are displayed on (see clockNow()), and whether the next
        picture is displayed whatever its time : the first one after
        play(), the one of a seek, of nextFrame().
    */
    uint64_t m_TimerId = 0;
    bool m_HasTimer    = false;
    double m_ClockBase = 0;
    double m_ClockTime = 0;
    bool m_ShowNext    = false;

    void scheduleDisplay(int delay);
    void clearTimer();
    double clockNow();
    bool peekFrame(Frame *frame, int offset);
    void takeFrame();
    void flushBuffers();
    void lockDecodeThread();
    void unlockDecodeThread();
    void closeFFMpeg();
};
// }}}

// {{{ VideoAudioSource
class VideoAudioSource : public AudioSource
{
public:
    VideoAudioSource(int out, Video *video, bool external)
        : AudioSource(out, video->m_Audio, external), m_Video(video){};

    /* Takes the next packet of sound the video read */
    bool buffer() override;
    void restart(double time);
    /*
        Never keeps the graph waiting : the sound of a video that has none
        for now (a file with pictures only for a while, a slow disk) is
        silent, the others go on. Its picture follows what is heard anyway.
    */
    bool isReady() override
    {
        return true;
    }

private:
    Video *m_Video;

    /* The graph took a block : the thread of the video decodes the next */
    void wakeup() override;
};
// }}}

} // namespace AV
} // namespace Nidium

#endif
