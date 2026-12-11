# AutoGate compatibility

openSAM can provide the animation datarefs used by existing AutoGate jetways, marshallers and docking displays. The component uses the original object-coordinate protocol and docking logic. It yields to a separate AutoGate provider detected through plugin identity or dataref ownership.

- [Architecture and lifecycle](ARCHITECTURE.md)
- [AutoGate provenance and licensing](../../third-party/autogate/NOTICE.md)
- [Standalone comparison and lifecycle harness](../../tests/autogate)

## Build and run the offline harness

Initialize the pinned SDK submodule with `git submodule update --init SDK`. The harness requires CMake, a C/C++ compiler and Python 3. Choose an out-of-tree output directory:

```sh
cmake -S tests/autogate -B ../openSAM-build/autogate-tests -DAG_SANITIZE=ON
cmake --build ../openSAM-build/autogate-tests
ctest --test-dir ../openSAM-build/autogate-tests --output-on-failure
```

The oracle uses unmodified AutoGate commit `2ad63d432fa07012cfbb810bfab0fb30cf237433` in a separate executable. Fixtures contain animation dataref read sequences, without scenery models, textures or OBJ contents. The harness emulates the SDK and does not launch a simulator or read an installed scenery collection.

## Plugin builds

Use the root CMake project and the existing platform configuration. macOS universal example:

```sh
cmake -S . -B ../openSAM-build/mac -DCMAKE_BUILD_TYPE=Release '-DCMAKE_OSX_ARCHITECTURES=x86_64;arm64' -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 -DBUILD_TESTS=OFF
cmake --build ../openSAM-build/mac
```

`cmake/toolchains/mingw-x86_64.cmake` provides a MinGW cross-build configuration. Supply target-platform zlib headers/libraries through the toolchain/sysroot as needed. Native Windows and Linux builds retain the existing root CMake branches.
