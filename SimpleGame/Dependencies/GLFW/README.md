# GLFW 3.5.1

The public headers, Windows backend and shared source files come from the [GLFW 3.5.1 release](https://github.com/glfw/glfw/tree/3.5.1). The upstream files are unmodified. See [LICENSE.md](LICENSE.md) for the distribution terms.

`GLFW.props` builds these C sources into SimpleGame with the selected MSVC toolset, configuration and target architecture. The solution needs the Visual Studio C++ desktop build tools and Windows SDK. Building GLFW requires no separate installation or download.

On AMD64 hosts, the Win32 configurations use the x64-hosted tools to build a 32-bit executable.
