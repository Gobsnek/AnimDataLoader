// Test-only stand-in so patch.h can be exercised on Linux x64.
#pragma once
#include <sys/mman.h>
#include <cstdint>
#include <strings.h>
using DWORD=uint32_t; struct SYSTEM_INFO{DWORD dwAllocationGranularity;};
inline void GetSystemInfo(SYSTEM_INFO*s){s->dwAllocationGranularity=65536;}
#define MEM_RESERVE 1
#define MEM_COMMIT 2
#define PAGE_READWRITE 3
#define PAGE_EXECUTE_READ 5
#define PAGE_EXECUTE_READWRITE 7
inline void* VirtualAlloc(void*p,size_t n,int,int pr){void*m=mmap(p,n,pr==3?3:7,MAP_PRIVATE|MAP_ANONYMOUS|(p?MAP_FIXED_NOREPLACE:0),-1,0);return m==MAP_FAILED?nullptr:m;}
inline bool VirtualProtect(void*p,size_t n,DWORD pr,DWORD*old){auto a=(uintptr_t)p&~4095ull;*old=7;return !mprotect((void*)a,((uintptr_t)p+n-a+4095)&~4095ull,pr==5?5:pr==3?3:7);}
inline void* GetCurrentProcess(){return nullptr;}
inline void FlushInstructionCache(void*,void*,size_t){}
