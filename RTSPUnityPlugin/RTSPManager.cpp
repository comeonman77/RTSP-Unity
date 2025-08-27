#include "RTSPManager.h"


void RTSPManager::DecodeLoop() 
{
    int frameCount = 0;
    auto fpsStartTime = std::chrono::steady_clock::now();

    while (isRunning) 
    {
        if (av_read_frame(formatContext, packet) >= 0) 
        {
            if (packet->stream_index == videoStreamIndex) 
            {
                int ret = avcodec_send_packet(codecContext, packet);
                if (ret < 0) 
                {
                    if (debugMode) { printf("[RTSP] Error sending packet for decoding\n"); }
                    av_packet_unref(packet);
                    continue;
                }

                while (ret >= 0) 
                {
                    ret = avcodec_receive_frame(codecContext, frame);
                    if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF || ret < 0) 
                    {
                        if (debugMode) { printf("[RTSP] Error during decoding\n"); }
                        frameReady = false;
                        isRunning = false;
                        break; 
                    }

                    // Convert frame to RGB
                    {
                        std::lock_guard<std::mutex> lock(frameMutex);

                        sws_scale(swsContext,
                            frame->data, frame->linesize, 0, codecContext->height,
                            rgbFrame->data, rgbFrame->linesize);

                        frameReady = true;
                        lastFrameTime = std::chrono::steady_clock::now();

                        frameCount++;

                        // Calculate FPS every second
                        auto now = std::chrono::steady_clock::now();
                        auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - fpsStartTime).count();
                        if (elapsed >= 1) 
                        {
                            currentFPS = frameCount;
                            frameCount = 0;
                            fpsStartTime = now;

                            if (debugMode) { printf("[RTSP] FPS: %d\n", currentFPS.load()); }
                        }
                    }
                }
            }
            av_packet_unref(packet);
        }
        else 
        {
            // Error or end of stream
            if (debugMode) { printf("[RTSP] Error reading frame or stream ended\n"); }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));

            // Try to reconnect
            if (isRunning) { av_seek_frame(formatContext, -1, 0, AVSEEK_FLAG_BACKWARD); }
        }
    }
}

int RTSPManager::Initialize(const char* rtspUrl) 
{
    try 
    {
        if (debugMode) 
        {
            printf("[RTSP] Initializing FFmpeg with URL: %s\n", rtspUrl);
            av_log_set_level(AV_LOG_DEBUG);
        }
        else 
        {
            av_log_set_level(AV_LOG_ERROR);
        }

        // Initialize FFmpeg
        //av_register_all();
        avformat_network_init();

        // Allocate format context
        formatContext = avformat_alloc_context();
        if (!formatContext) 
        {
            lastError = "Failed to allocate format context";
            return -1;
        }

        // Set options for RTSP
        AVDictionary* options = nullptr;
        av_dict_set(&options, "rtsp_transport", "tcp", 0);  // Use TCP for more reliability
        av_dict_set(&options, "buffer_size", "2048000", 0); // 2MB buffer
        av_dict_set(&options, "max_delay", "100000", 0);    // 100ms max delay
        av_dict_set(&options, "stimeout", "5000000", 0);     // 5 second timeout
        av_dict_set(&options, "fflags", "nobuffer", 0);      // Reduce buffering
        av_dict_set(&options, "flags", "low_delay", 0);      // Low latency mode

        // Open RTSP stream
        int ret = avformat_open_input(&formatContext, rtspUrl, nullptr, &options);
        av_dict_free(&options);

        if (ret < 0) 
        {
            char errbuf[256];
            av_strerror(ret, errbuf, sizeof(errbuf));
            lastError = std::string("Failed to open RTSP stream: ") + errbuf;
            return -2;
        }

        // Get stream information
        ret = avformat_find_stream_info(formatContext, nullptr);
        if (ret < 0) 
        {
            lastError = "Failed to find stream information";
            return -3;
        }

        // Find video stream
        videoStreamIndex = -1;
        for (unsigned int i = 0; i < formatContext->nb_streams; i++)
        {
            if (formatContext->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) 
            {
                videoStreamIndex = i;
                break;
            }
        }

        if (videoStreamIndex == -1) 
        {
            lastError = "No video stream found";
            return -4;
        }

        AVStream* videoStream = formatContext->streams[videoStreamIndex];
        AVCodecParameters* codecParams = videoStream->codecpar;

        // Find decoder
        codec = avcodec_find_decoder(codecParams->codec_id);
        if (!codec) 
        {
            lastError = "Failed to find codec";
            return -5;
        }

        // Allocate codec context
        codecContext = avcodec_alloc_context3(codec);
        if (!codecContext) 
        {
            lastError = "Failed to allocate codec context";
            return -6;
        }

        // Copy codec parameters
        ret = avcodec_parameters_to_context(codecContext, codecParams);
        if (ret < 0) 
        {
            lastError = "Failed to copy codec parameters";
            return -7;
        }

        // Open codec
        ret = avcodec_open2(codecContext, codec, nullptr);
        if (ret < 0) 
        {
            lastError = "Failed to open codec";
            return -8;
        }

        // Get stream dimensions
        streamWidth = codecContext->width;
        streamHeight = codecContext->height;

        if (streamWidth <= 0 || streamHeight <= 0) 
        {
            lastError = "Invalid stream dimensions";
            return -9;
        }

        if (debugMode) 
        {
            printf("[RTSP] Stream opened: %dx%d, codec: %s\n",
                streamWidth, streamHeight, codec->name);
        }

        // Allocate frames
        frame = av_frame_alloc();
        rgbFrame = av_frame_alloc();
        if (!frame || !rgbFrame) 
        {
            lastError = "Failed to allocate frames";
            return -10;
        }

        // Allocate buffer for RGB frame
        int numBytes = av_image_get_buffer_size(AV_PIX_FMT_RGB24,
            streamWidth, streamHeight, 32);
        buffer = (uint8_t*)av_malloc(numBytes * sizeof(uint8_t));

        av_image_fill_arrays(rgbFrame->data, rgbFrame->linesize, buffer,
            AV_PIX_FMT_RGB24, streamWidth, streamHeight, 32);

        // Create SWS context for conversion
        swsContext = sws_getContext(
            codecContext->width, codecContext->height, codecContext->pix_fmt,
            streamWidth, streamHeight, AV_PIX_FMT_RGB24,
            SWS_BILINEAR, nullptr, nullptr, nullptr
        );

        if (!swsContext) 
        {
            lastError = "Failed to create SWS context";
            return -11;
        }

        // Allocate packet
        packet = av_packet_alloc();
        if (!packet) 
        {
            lastError = "Failed to allocate packet";
            return -12;
        }

        // Start decode thread
        isRunning = true;
        decodeThread = std::thread(&RTSPManager::DecodeLoop, this);

        return 0;

    }
    catch (const std::exception& e) 
    {
        lastError = e.what();
        return -99;
    }
}

void RTSPManager::GetResolution(int* width, int* height) 
{
    *width = streamWidth;
    *height = streamHeight;
}

bool RTSPManager::GetFrame(unsigned char* textureData, int width, int height) 
{
    if (!frameReady || !textureData) { return false; }

    std::lock_guard<std::mutex> lock(frameMutex);

    try 
    {
        // Check if we need to resize
        if (width != streamWidth || height != streamHeight) 
        {
            // Create temporary SWS context for resizing
            SwsContext* resizeContext = sws_getContext(
                streamWidth, streamHeight, AV_PIX_FMT_RGB24,
                width, height, AV_PIX_FMT_RGB24,
                SWS_BILINEAR, nullptr, nullptr, nullptr
            );

            if (resizeContext) 
            {
                AVFrame* tempFrame = av_frame_alloc();
                uint8_t* tempBuffer = (uint8_t*)av_malloc(width * height * 3);

                av_image_fill_arrays(tempFrame->data, tempFrame->linesize, tempBuffer,
                    AV_PIX_FMT_RGB24, width, height, 32);

                sws_scale(resizeContext,
                    rgbFrame->data, rgbFrame->linesize, 0, streamHeight,
                    tempFrame->data, tempFrame->linesize);

                // Copy and flip for Unity (Unity textures are upside down)
                for (int y = 0; y < height; y++) 
                {
                    memcpy(textureData + (y * width * 3),
                        tempFrame->data[0] + ((height - 1 - y) * tempFrame->linesize[0]),
                        width * 3);
                }

                av_free(tempBuffer);
                av_frame_free(&tempFrame);
                sws_freeContext(resizeContext);
            }
            else 
            {
                return false;
            }
        }
        else 
        {
            // Direct copy with vertical flip for Unity
            for (int y = 0; y < height; y++) 
            {
                memcpy(textureData + (y * width * 3),
                    rgbFrame->data[0] + ((height - 1 - y) * rgbFrame->linesize[0]),
                    width * 3);
            }
        }

        frameReady = false;
        return true;

    }
    catch (const std::exception& e) 
    {
        lastError = e.what();
        return false;
    }
}

void RTSPManager::Release() 
{
    isRunning = false;

    if (decodeThread.joinable()) 
    {
        decodeThread.join();
    }

    if (swsContext) 
    {
        sws_freeContext(swsContext);
        swsContext = nullptr;
    }

    if (buffer) 
    {
        av_free(buffer);
        buffer = nullptr;
    }

    if (rgbFrame) 
    {
        av_frame_free(&rgbFrame);
    }

    if (frame) 
    {
        av_frame_free(&frame);
    }

    if (packet) 
    {
        av_packet_free(&packet);
    }

    if (codecContext) 
    {
        avcodec_free_context(&codecContext);
    }

    if (formatContext) 
    {
        avformat_close_input(&formatContext);
        avformat_free_context(formatContext);
        formatContext = nullptr;
    }
}

bool RTSPManager::IsReady() const 
{
    return frameReady.load();
}

void RTSPManager::SetDebug(bool enable) 
{
    debugMode = enable;
    av_log_set_level(enable ? AV_LOG_DEBUG : AV_LOG_ERROR);
}

const char* RTSPManager::GetError() const 
{
    return lastError.c_str();
}

int RTSPManager::GetFPS() const 
{
    return currentFPS.load();
}
