#ifndef __DEBUG_H__
#define __DEBUG_H__

#include "basic_head.h"
#if !defined(__RJF_WINDOWS__)
#include <execinfo.h>
#endif

namespace basic {
extern std::string dump_stack(void);
}

#endif