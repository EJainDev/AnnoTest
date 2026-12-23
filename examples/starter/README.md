# AnnoTest starter

Use GCC with C++26 reflection (16 or newer), CMake 4.3.3 or newer and Ninja.
From the repository root, build and install into a private prefix. The first
configuration fetches pinned StructuralTuple and SerialXML sources using Git.

```sh
cmake -S . -B build/library -G Ninja -DCMAKE_CXX_COMPILER=g++-16 \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_EXAMPLES=OFF
cmake --build build/library
cmake --install build/library --prefix "$PWD/build/prefix"
cmake -S examples/starter -B build/starter -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-16 \
  -DCMAKE_PREFIX_PATH="$PWD/build/prefix"
cmake --build build/starter
ctest --test-dir build/starter --no-tests=error --output-on-failure
build/starter/arithmetic_tests --list
```

Expect three passing cases. Change the expected square of 3 to 8 and rerun
the build and CTest to see one failed row. Restore 9 before continuing.
Copy CMakeLists.txt and main.cpp into your own directory to start a suite.
Use the same toolchain as the installation and an absolute prefix path.
