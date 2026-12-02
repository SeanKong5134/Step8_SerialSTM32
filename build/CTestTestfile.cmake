# CMake generated Testfile for 
# Source directory: /home/kxp/Desktop/RM_ws/StepByStep/Step8_SerialSTM32
# Build directory: /home/kxp/Desktop/RM_ws/StepByStep/Step8_SerialSTM32/build
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test(step8_selftest "/home/kxp/Desktop/RM_ws/StepByStep/Step8_SerialSTM32/build/step8" "--self-test")
set_tests_properties(step8_selftest PROPERTIES  _BACKTRACE_TRIPLES "/home/kxp/Desktop/RM_ws/StepByStep/Step8_SerialSTM32/CMakeLists.txt;46;add_test;/home/kxp/Desktop/RM_ws/StepByStep/Step8_SerialSTM32/CMakeLists.txt;0;")
subdirs("include/CSerialPort")
