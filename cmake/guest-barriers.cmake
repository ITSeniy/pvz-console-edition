# ReXGlue 0.10.0 emits nothing for the PowerPC memory barriers, because x86
# already keeps the order they ask for. ARM64 does not. Copy one generated file
# and put a fence after each barrier comment.
# Usage: cmake -Dinput=<cpp> -Doutput=<cpp> -P guest-barriers.cmake
file(READ "${input}" text)
string(REGEX MATCHALL "// (sync|lwsync|eieio)[ \t\r\n]" expected "${text}")
list(LENGTH expected expected_count)
# mfmsr and mtmsrd already come with fences of their own.
string(REGEX MATCHALL "std::atomic_thread_fence\\(" present "${text}")
list(LENGTH present present_count)
string(REGEX REPLACE "(\n[ \t]*// )(sync)([ \t\r]*\n)"
    "\\1\\2\\3\tstd::atomic_thread_fence(std::memory_order_seq_cst);\n" text "${text}")
string(REGEX REPLACE "(\n[ \t]*// )(lwsync|eieio)([ \t\r]*\n)"
    "\\1\\2\\3\tstd::atomic_thread_fence(std::memory_order_acq_rel);\n" text "${text}")
string(REGEX MATCHALL "std::atomic_thread_fence\\(" added "${text}")
list(LENGTH added added_count)
math(EXPR added_count "${added_count} - ${present_count}")
if(NOT added_count EQUAL expected_count)
    message(FATAL_ERROR "${input}: ${expected_count} guest barriers, but ${added_count} fences added")
endif()
file(WRITE "${output}" "#include <atomic>\n${text}")
