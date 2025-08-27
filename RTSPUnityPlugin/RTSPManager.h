#pragma once

#include <mutex>
#include <thread>
#include <atomic>
#include <string>
#include <chrono>
#include <queue>
#include "pch.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libswscale/swscale.h>
#include <libavutil/time.h>
}

#pragma comment(lib, "avcodec.lib")
#pragma comment(lib, "avformat.lib")
#pragma comment(lib, "avutil.lib")
#pragma comment(lib, "swscale.lib")

class RTSPManager 
{
private:
    AVFormatContext* formatContext;
    AVCodecContext* codecContext;
    const AVCodec* codec;
    AVPacket* packet;
    AVFrame* frame;
    AVFrame* rgbFrame;
    SwsContext* swsContext;

    uint8_t* buffer;

    std::mutex frameMutex;
    std::atomic<bool> frameReady;
    std::atomic<bool> isRunning;
    std::thread decodeThread;

    int streamWidth;
    int streamHeight;
    int videoStreamIndex;

    std::string lastError;
    bool debugMode;

    std::chrono::steady_clock::time_point lastFrameTime;
    std::atomic<int> currentFPS;

    void DecodeLoop();

public:
    RTSPManager() : formatContext(nullptr), codecContext(nullptr), codec(nullptr),
        packet(nullptr), frame(nullptr), rgbFrame(nullptr),
        swsContext(nullptr), buffer(nullptr),
        frameReady(false), isRunning(false),
        streamWidth(0), streamHeight(0), videoStreamIndex(-1),
        debugMode(false), currentFPS(0) {
    }

    ~RTSPManager() { Release(); }

    int Initialize(const char* rtspUrl);

    void GetResolution(int* width, int* height);

    bool GetFrame(unsigned char* textureData, int width, int height);

    void Release();

    bool IsReady() const;

    void SetDebug(bool enable);

    const char* GetError() const;

    int GetFPS() const;
};
