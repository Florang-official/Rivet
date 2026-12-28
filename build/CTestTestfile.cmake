# CMake generated Testfile for 
# Source directory: /home/janek_keluc/rivet
# Build directory: /home/janek_keluc/rivet/build
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test([=[rivet_targets]=] "/usr/bin/python3" "/home/janek_keluc/rivet/tests/test_targets.py" "/home/janek_keluc/rivet/build/rivet" "/home/janek_keluc/rivet/examples/hello.rv")
set_tests_properties([=[rivet_targets]=] PROPERTIES  _BACKTRACE_TRIPLES "/home/janek_keluc/rivet/CMakeLists.txt;22;add_test;/home/janek_keluc/rivet/CMakeLists.txt;0;")
