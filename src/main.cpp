#include "ui/app.hpp"
using namespace flow;
int WINAPI wWinMain(HINSTANCE inst,HINSTANCE,LPWSTR,int) {
    HANDLE mutex=CreateMutexW(nullptr,TRUE,L"Local\\SoftDownload.Win32.1");
    if(mutex && GetLastError()==ERROR_ALREADY_EXISTS) {
        HWND other=FindWindowW(className,nullptr);
        if(other){DWORD pid=0;GetWindowThreadProcessId(other,&pid);AllowSetForegroundWindow(pid);PostMessageW(other,WM_APP+2,0,0);}
        CloseHandle(mutex);return 0;
    }
    WSADATA ws{};
    if(WSAStartup(MAKEWORD(2,2),&ws))return 1;
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    int result=0;
    {
        App app;
        if(!app.init(inst)){
            MessageBoxW(nullptr,L"无法初始化窗口或图形组件。",L"SoftDownload（轻流）1.0.0",MB_ICONERROR);
            result=1;
        }else{
            MSG msg{};
            while(GetMessageW(&msg,nullptr,0,0)>0)app.pump(msg);
        }
    }
    CoUninitialize();WSACleanup();
    if(mutex)CloseHandle(mutex);
    return result;
}
