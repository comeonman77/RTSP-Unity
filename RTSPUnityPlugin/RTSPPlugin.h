#pragma once
#include "pch.h"
#include "RTSPManager.h"

#ifdef RTSPPLUGIN_EXPORTS
#define RTSP_API extern "C" __declspec(dllexport)
#else
#define RTSP_API extern "C" __declspc(dllimport)
#endif


// Core Functions
RTSP_API int InitializeRTSP(const char* rtspurl);
RTSP_API void GetStreamResolution(int* width, int* height);
RTSP_API bool CaptureFrame(unsigned char* textureData, int width, int height);
RTSP_API void ReleaseRTSP();
RTSP_API int SwitchStream(const char* newUrl);
RTSP_API bool IsFrameReady();

// Debug Functions
RTSP_API void SetDebugMode(bool enable);
RTSP_API const char* GetError();
RTSP_API int GetCurrentFPS();
