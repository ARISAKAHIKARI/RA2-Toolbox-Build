#pragma once
#include <stdint.h>
namespace assist::targetselection {
enum class Ownership:uint8_t { Unknown,Idle,NativeAutomatic,ToolAutomatic,Manual,OtherTask };
}
