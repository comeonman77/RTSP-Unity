#include "RTSPPlugin.h"

// Global instance
static RTSPManager* g_rtspManager = nullptr;
static std::mutex g_managerMutex;

// DLL Entry Point
BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved) 
{
    switch (ul_reason_for_call) 
    {
        case DLL_PROCESS_ATTACH:
            break;
        case DLL_THREAD_ATTACH:
            break;
        case DLL_THREAD_DETACH:
            break;
        case DLL_PROCESS_DETACH:
            if (g_rtspManager) 
            {
                delete g_rtspManager;
                g_rtspManager = nullptr;
            }
            break;
    }
    return TRUE;
}

RTSP_API int InitializeRTSP(const char* rtspUrl) 
{
    std::lock_guard<std::mutex> lock(g_managerMutex);

    if (g_rtspManager) { delete g_rtspManager; }

    g_rtspManager = new RTSPManager();
    return g_rtspManager->Initialize(rtspUrl);
}

RTSP_API void GetStreamResolution(int* width, int* height) 
{
    if (g_rtspManager) 
    {
        g_rtspManager->GetResolution(width, height);
    }
    else 
    {
        *width = 0;
        *height = 0;
    }
}

RTSP_API bool CaptureFrame(unsigned char* textureData, int width, int height) 
{
    if (!g_rtspManager) return false;
    return g_rtspManager->GetFrame(textureData, width, height);
}

RTSP_API void ReleaseRTSP() 
{
    std::lock_guard<std::mutex> lock(g_managerMutex);

    if (g_rtspManager) 
    {
        delete g_rtspManager;
        g_rtspManager = nullptr;
    }
}

RTSP_API int SwitchStream(const char* newRtspUrl) 
{
    return InitializeRTSP(newRtspUrl);
}

RTSP_API bool IsFrameReady() 
{
    if (!g_rtspManager) return false;
    return g_rtspManager->IsReady();
}

RTSP_API void SetDebugMode(bool enable) 
{
    if (g_rtspManager) 
    {
        g_rtspManager->SetDebug(enable);
    }
}

RTSP_API const char* GetError() 
{
    if (!g_rtspManager) return "Manager not initialized";
    return g_rtspManager->GetError();
}

RTSP_API int GetCurrentFPS() 
{
    if (!g_rtspManager) return 0;
    return g_rtspManager->GetFPS();
}