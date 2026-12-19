/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef av_av_h__
#define av_av_h__

#include <atomic>
#include <stdint.h>
#include <string.h>
#include <stdio.h>

#include <mutex>
#include <condition_variable>

#include <ape_netlib.h>

#include "IO/Stream.h"
#include "Core/Messages.h"

extern "C" {
#include <libavutil/time.h>
}

struct AVFormatContext;
struct AVIOContext;
struct AVDictionary;

namespace Nidium {
namespace AV {

#define NIDIUM_AVIO_BUFFER_SIZE 32768
/* Audio processing buffer multiplier (must be power of 2) */
#define NIDIUM_AUDIO_BUFFER_MULTIPLIER 1
/* Max size for the resampling buffer */

#define SOURCE_EVENT_PLAY 0x01
#define SOURCE_EVENT_PAUSE 0x02
#define SOURCE_EVENT_STOP 0x03
#define SOURCE_EVENT_EOF 0x04
#define SOURCE_EVENT_ERROR 0x05
#define SOURCE_EVENT_BUFFERING 0x06
#define SOURCE_EVENT_READY 0x07
/* A seek ended (it may have failed : an error event came first) */
#define SOURCE_EVENT_SEEK 0x08

#define NIDIUM_PTHREAD_VAR_DECL(name) \
    pthread_cond_t name;              \
    pthread_mutex_t name##Lock;       \
    bool name##Cond;

#define NIDIUM_PTHREAD_VAR_INIT(name)     \
    pthread_cond_init(name, NULL);        \
    pthread_mutex_init(name##Lock, NULL); \
    *(name##Cond) = false;

/*
    The flag is only read and written with the lock held : a signal sent
    between the test of the flag and pthread_cond_wait() would be lost.
*/
#define NIDIUM_PTHREAD_WAIT(mutexRef)                    \
    {                                                    \
        pthread_mutex_lock(mutexRef##Lock);              \
        while (*(mutexRef##Cond) == false) {             \
            pthread_cond_wait(mutexRef, mutexRef##Lock); \
        }                                                \
        *(mutexRef##Cond) = false;                       \
        pthread_mutex_unlock(mutexRef##Lock);            \
    }

#define NIDIUM_PTHREAD_SIGNAL(mutexRef)       \
    {                                         \
        pthread_mutex_lock(mutexRef##Lock);   \
        *(mutexRef##Cond) = true;             \
        pthread_cond_signal(mutexRef);        \
        pthread_mutex_unlock(mutexRef##Lock); \
    }

class AudioTrack;
class AVSource;

// {{{ AVReader
/*
    What FFmpeg reads a source from. read() and seek() are called by the
    thread decoding the source and can block; finish() (any thread) makes
    them return at once, now and later.
*/
class AVReader
{
public:
    AVReader() {};

    /*
        The source is being closed : what its thread gets from FFmpeg from
        now on (errors of reads and seeks) isn't worth an event.
    */
    bool isFinished() const
    {
        return m_Finished;
    }

    virtual void finish() = 0;
    virtual ~AVReader(){};

protected:
    std::atomic<bool> m_Finished{ false };
};
// }}}

// {{{ AVBufferReader
class AVBufferReader : public AVReader
{
public:
    AVBufferReader(uint8_t *buffer, unsigned long bufferSize);
    static int read(void *opaque, uint8_t *buffer, int size);
    static int64_t seek(void *opaque, int64_t offset, int whence);

    void finish()
    {
        m_Finished = true;
    };
    ~AVBufferReader(){};

private:
    uint8_t *m_Buffer;
    unsigned long m_BufferSize;
    unsigned long m_Pos;
};
// }}}

// {{{ AVStreamReader
/*
    Reads an IO::Stream, which belongs to the main thread : the thread of
    the source asks it for each packet with a message and waits for the
    answer, then for more data when the stream has none yet (network).
    It must not hold a lock that the main thread can take.
*/
class AVStreamReader : public AVReader, public Core::Messages
{
public:
    AVStreamReader(const char *src, AVSource *source);

    AVSource *m_Source;
    int64_t m_TotalRead = 0;

    static int read(void *opaque, uint8_t *buffer, int size);
    static int64_t seek(void *opaque, int64_t offset, int whence);

    void onAvailableData(size_t len);
    void finish();
    ~AVStreamReader();

private:
    enum StreamMessage
    {
        kStream_Seek,
        kStream_Read,
        kStream_Stop
    };

    bool fillBuffer(uint8_t *buffer, int size, int *copied);
    int _read(uint8_t *buffer, int size);
    void onMessage(const Core::SharedMessages::Message &msg);
    bool streamMessage(AVStreamReader::StreamMessage ev, bool evenFinished = false);
    bool isGenesisThread();

    IO::Stream *m_Stream;
    pthread_t m_GenesisThread;

    bool m_Opened               = false;

    size_t m_StreamRead         = 0;
    size_t m_StreamPacketSize   = 0;
    int m_StreamErr             = -1;
    size_t m_StreamSeekPos      = 0;
    off_t m_StreamSize          = 0;
    unsigned const char *m_StreamBuffer = nullptr;

    std::mutex m_DataAvailMutex;
    std::condition_variable m_DataAvailCond;
    bool m_HaveDataAvailable = false;

    std::mutex m_PostMessageMutex;
    std::condition_variable m_PostMessageCond;
    bool m_MessagePosted = false;
};
// }}}

// {{{ AudioParameters
struct AudioParameters
{
    int m_AskedBufferSize, m_BufferSize, m_Channels, m_SampleFmt, m_SampleRate,
        m_FramesPerBuffer;
    AudioParameters(int askedBufferSize,
                    int bufferSize,
                    int channels,
                    int sampleFmt,
                    int sampleRate)
        : m_AskedBufferSize(askedBufferSize), m_BufferSize(bufferSize),
          m_Channels(channels), m_SampleFmt(sampleFmt),
          m_SampleRate(sampleRate),
          m_FramesPerBuffer(bufferSize / sampleFmt)
    {
    }
};
// }}}

// {{{ Enums and texts
// {{{ Shared messages enum
enum
{
    NIDIUM_AUDIO_CALLBACK,
    NIDIUM_AUDIO_NODE_SET,
    NIDIUM_AUDIO_NODE_CALLBACK,
    NIDIUM_AUDIO_NODE_ONSET_CALLBACK, // XXX : Not used
    NIDIUM_AUDIO_SOURCE_CALLBACK,     // XXX : Not used
    NIDIUM_AUDIO_TRACK_CALLBACK,      // XXX : Not used
    NIDIUM_AUDIO_SHUTDOWN,            // XXX : Not used
};
// }}}

// {{{ Error code and description
enum
{
    ERR_NONE,
    ERR_FAILED_OPEN,
    ERR_READING,
    ERR_NO_INFORMATION,
    ERR_NO_AUDIO,
    ERR_NO_VIDEO,
    ERR_NO_CODEC,
    ERR_OOM,
    ERR_NO_RESAMPLING_CONVERTER,
    ERR_NO_VIDEO_CONVERTER,
    ERR_INIT_VIDEO_AUDIO,
    ERR_DECODING,
    ERR_SEEKING,
    ERR_INTERNAL,
    ERR_IO,
    ERR_MAX
};

const char *const AVErrorsStr[ERR_MAX]
    = { "No error",
        "Failed to open media file",
        "Failed to read media file",
        "Failed to find stream information",
        "No audio stream",
        "No video stream",
        "No codec available to decode stream",
        "Out of memory",
        "No resampling converter available",
        "No video converter available",
        "Failed to init audio stream from video",
        "Failed to decode stream",
        "Failed to seek",
        "Internal error",
        "Input/Output error" };
// }}}
// }}}

// {{{ AVSourceEvent
// Used for event (play, pause, stop, error, buffered...)
struct AVSourceEvent
{
    int m_Ev;
    Core::Args m_Args;
    bool m_FromThread;
    AVSourceEvent(int ev, bool fromThread)
        : m_Ev(ev), m_FromThread(fromThread){};
};
// }}}

// {{{ AVSourceEventInterface
class AVSourceEventInterface
{
public:
    AVSourceEventInterface() {};

    /*
        The object that gets the events : each one is a message whose data
        is the AVSourceEvent (to delete) and whose event is the one of the
        source. It's a handle because the source and its threads send
        events at any time, also once what listened to them is gone.
        An empty handle disables the events.
    */
    void setEventTarget(const Core::Messages::Handle &target)
    {
        std::lock_guard<std::mutex> lock(m_EventLock);
        m_EventTarget = target;
    };

    AVSourceEvent *createEvent(int ev, bool fromThread)
    {
        return new AVSourceEvent(ev, fromThread);
    };

    void sendEvent(int type, int value, bool fromThread)
    {
        AVSourceEvent *ev = this->createEvent(type, fromThread);
        ev->m_Args[0].set(value);
        this->sendEvent(ev);
    };

    void sendEvent(AVSourceEvent *ev)
    {
        Core::Messages::Handle target;

        {
            std::lock_guard<std::mutex> lock(m_EventLock);
            target = m_EventTarget;
        }

        if (!target.postMessage(ev, ev->m_Ev)) {
            /* Nobody listens (anymore) */
            delete ev;
        }
    };

private:
    /* The target is set by the main thread, the events come from any */
    std::mutex m_EventLock;
    Core::Messages::Handle m_EventTarget;
};
// }}}

// {{{ AVSource
class AVSource : public Core::Messages, public AVSourceEventInterface
{
public:
    AVSource();

    friend class AVStreamReader;

    /* A source is used by its thread, the main one and the one of the graph : what they share is atomic */
    std::atomic<bool> m_Opened{ false };
    std::atomic<bool> m_Eof;
    static pthread_mutex_t m_FfmpegLock;

    virtual void play() = 0;
    virtual void pause() = 0;
    virtual void stop() = 0;
    virtual void close() = 0;
    virtual int open(const char *src) = 0;
    virtual int open(void *buffer, int size) = 0;
    virtual int openInit() = 0;

    virtual double getClock() = 0;
    virtual void seek(double time) = 0;
    /* A seek was asked and not done yet : SOURCE_EVENT_SEEK comes when it's done */
    bool seekPending() const
    {
        return m_DoSemek;
    }
    double getDuration();
    int getBitrate();
    AVDictionary *getMetadata();
    AVFormatContext *getAVFormatContext();

    /* What a source asks to itself from its threads, for the main one to do */
    enum
    {
        MSG_CLOSE,
        MSG_PLAY
    };

    virtual ~AVSource() {};
protected:
    AVFormatContext *m_Container;

    std::atomic<bool> m_Seeking;
    std::atomic<bool> m_DoSemek;
    std::atomic<double> m_DoSeekTime;
    int m_SeekFlags;
    std::atomic<int> m_Error;

    std::atomic<bool> m_SourceDoOpen;

    /* The I/O context given to FFmpeg, when the source reads by itself */
    AVIOContext *m_IOContext = nullptr;
    /* The end of the file was reached, the decoder gives its last frames */
    bool m_Draining = false;

    int readError(int err);
    void freeIOContext();

    void onMessage(const Core::SharedMessages::Message &msg);
};
// }}}

} // namespace AV
} // namespace Nidium

#endif
