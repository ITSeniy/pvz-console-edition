# Usage: cmake -Dscript=<guest-barriers.cmake> -Dwork=<dir> -P guest_barriers_test.cmake
file(MAKE_DIRECTORY "${work}")
set(source "DEFINE_REX_FUNC(sub_1) {\n\t// lwsync \n\t// addi r8,r11,1\n\tx[1] = \"a;b\\n\";\n\t// sync \n\t// eieio \nloc_1:\n\t// mfmsr r9\n\tstd::atomic_thread_fence(std::memory_order_seq_cst);\n\t// isync \n\treturn;\n}\n")
file(WRITE "${work}/in.cpp" "${source}")
execute_process(COMMAND "${CMAKE_COMMAND}" "-Dinput=${work}/in.cpp" "-Doutput=${work}/out.cpp" -P "${script}"
    COMMAND_ERROR_IS_FATAL ANY)
file(READ "${work}/out.cpp" actual)
set(weak "\tstd::atomic_thread_fence(std::memory_order_acq_rel);\n")
set(full "\tstd::atomic_thread_fence(std::memory_order_seq_cst);\n")
set(wanted "#include <atomic>\nDEFINE_REX_FUNC(sub_1) {\n\t// lwsync \n${weak}\t// addi r8,r11,1\n\tx[1] = \"a;b\\n\";\n\t// sync \n${full}\t// eieio \n${weak}loc_1:\n\t// mfmsr r9\n\tstd::atomic_thread_fence(std::memory_order_seq_cst);\n\t// isync \n\treturn;\n}\n")
if(NOT actual STREQUAL wanted)
    message(FATAL_ERROR "Unexpected output:\n${actual}")
endif()
# A barrier the script cannot place must stop the build.
file(WRITE "${work}/bad.cpp" "\n\tx = 1; // lwsync \n")
execute_process(COMMAND "${CMAKE_COMMAND}" "-Dinput=${work}/bad.cpp" "-Doutput=${work}/bad-out.cpp" -P "${script}"
    RESULT_VARIABLE result ERROR_QUIET)
if(result EQUAL 0)
    message(FATAL_ERROR "A misplaced barrier was accepted")
endif()
