# AnnoTest 1.0.1 starter

Choose the GCC 16.2.0 or Bloomberg clang-p2996 dev container. Both provide
Ninja and CMake 4.4.3 (minimum 4.3.3). Run from the repository root.
The container sets `CXX` and the Clang container supplies libc++ and the
reflection flags. Git fetches pinned StructuralTuple and SerialXML sources.

```sh
out="$PWD/build/starter-$CXX"
cmake -S . -B "$out/library" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_EXAMPLES=OFF
cmake --build "$out/library" --parallel 2
cmake --install "$out/library" --prefix "$out/prefix"
cmake -S examples/starter -B "$out/app" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$out/prefix"
cmake --build "$out/app" --parallel 2
ctest --test-dir "$out/app" --no-tests=error --output-on-failure
"$out/app/arithmetic_tests" --list
```

Expect three passing cases. Change the expected square of 3 to 8 and rerun
the build and CTest to see one failed row. Restore 9 before continuing.
Copy CMakeLists.txt and main.cpp into your own directory to start a suite.
Use the same toolchain as the installation and an absolute prefix path.
