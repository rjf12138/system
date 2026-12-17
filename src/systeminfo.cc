#include "system.h"

#ifdef __RJF_WINDOWS__
#include <windows.h>
#endif

namespace os {
SystemInfo::SystemInfo(void)
{

}

SystemInfo::~SystemInfo(void)
{

}

int 
SystemInfo::get_nprocs(void)
{
#ifdef __RJF_LINUX__
    return ::get_nprocs();
#elif defined(__RJF_WINDOWS__)
#ifdef ALL_PROCESSOR_GROUPS
    DWORD count = ::GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    if (count > 0) {
        return static_cast<int>(count);
    }
#endif
    SYSTEM_INFO info;
    ::GetSystemInfo(&info);
    return static_cast<int>(info.dwNumberOfProcessors);
#else
    return 0;
#endif
}

int 
SystemInfo::get_nprocs_conf(void)
{
#ifdef __RJF_LINUX__
    return ::get_nprocs_conf();
#elif defined(__RJF_WINDOWS__)
#ifdef ALL_PROCESSOR_GROUPS
    DWORD count = ::GetMaximumProcessorCount(ALL_PROCESSOR_GROUPS);
    if (count > 0) {
        return static_cast<int>(count);
    }
#endif
    SYSTEM_INFO info;
    ::GetSystemInfo(&info);
    return static_cast<int>(info.dwNumberOfProcessors);
#else
    return 0;
#endif
}

}