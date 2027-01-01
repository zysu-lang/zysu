<p align="center"><img src="editor/zed/icons/zysu.svg" width="110" alt="Zysu"></p>

# zysu

Zysu is an experimental, statically typed programming language with Elixir-style
syntax. It compiles to native code through LLVM and has no tracing garbage collector:
the compiler decides where each value is freed.

It is a personal project, made for fun and entirely vibecoded: AI models wrote the
code, and one person directed the work. The compiler and the standard library are
written in zysu, and the compiler compiles itself.

> **Zysu is not ready for production.** The language changes between versions, and
> its network and cryptography code has not had a security audit.

```elixir
mod Counter do
  pub type Message = {:add, Int} | {:total, Reply(Int)}

  pub fn counting(total: Int) :: :ok receives Message do
    receive do
      {:add, n} ->
        counting(total + n)

      {:total, asker} ->
        reply asker, total
        counting(total)
    end
  end
end

pub fn main(args: [String]) :: :ok do
  let counter: Pid(Counter.Message) = spawn fn -> Counter.counting(0) end
  send counter, {:add, 2}
  send counter, {:add, 40}
  let total = call counter, fn r -> {:total, r} end
  print("total: #{total}")
end
```

Save it as `counter.sz` and run it. It prints `total: 42`:

    zysu counter.sz -o counter && ./counter

## What it is

- **Elixir-style syntax with static types.** Modules, pipes, atoms and pattern
  matching, with unions, generics and records checked at compile time. A `case` must
  cover every possibility, and a value that may be missing has the type `T?`.
- **Mutable value semantics**, after the model of [Hylo](https://www.hylo-lang.org). Every
  value has one owner and is freed at its last use. Copies of immutable data share memory
  through a reference count. By default the compiler decides when to copy and move; `var`,
  `copy`, `sink` and `inout` give explicit control.
- **Lightweight processes.** `spawn`, `send` and `receive` with typed messages, plus
  links, monitors, supervisors and `GenServer`.
- **A broad standard library.** Files, JSON, TOML, regular expressions, dates and time
  zones, TCP, UDP, TLS, DNS, HTTP/1.1, HTTP/2, HTTP/3 and WebSocket.
- **One command** to build, run, test, format and manage packages.

## Goals

- Servers that are easy to read and ship as a single native program.
- Errors found at compile time rather than in operation.
- The process model of Elixir and Erlang, without a virtual machine.
- To learn how far a language can go when AI models write all of its code.

## What it is not

- **A production tool.** Expect breaking changes and undiscovered bugs.
- **Audited software.** TLS and the basic cryptography come from BoringSSL; the
  protocols around them are implemented here. QUIC, HTTP/3, mDNS and the DNS server are
  the least tested parts.
- **An implementation of Elixir or Erlang.** It does not run on the BEAM, does not use
  Hex packages, and has no hot code reloading or distribution between machines.
- **A supported product.** There is no roadmap, and no commitment to support or
  continue it.

## Install

    git clone https://github.com/zysu-lang/zysu
    cd zysu
    make
    make install

This puts `zysu` in `~/.local/bin`, which has to be in your `PATH`, and the library in
`~/.local/lib/zysu`. Use `make install PREFIX=/usr/local` for another place, and
`make uninstall` to remove it.

`make` downloads the last released `zysu`, which builds this one, and LLVM, about
200 MB. You also need `make`, `git`, `curl` and:

| System | What to install | State |
|---|---|---|
| macOS 15 or newer, Apple Silicon | `xcode-select --install` | supported |
| Linux x86-64, glibc 2.35 or newer | the development files of glibc and gcc | supported |
| Linux ARM64, glibc 2.35 or newer | the same | less tested |
| Windows, and Macs with Intel | | no |

## First program

    mkdir -p hello/src && cd hello
    printf '[project]\nname = "hello"\n' > zysu.toml
    printf 'pub fn main(args: [String]) :: :ok, do: print("hello")\n' > src/main.sz
    zysu run

`zysu build` leaves the program in `build/bin`, `zysu test` runs what is in `tests/`,
`zysu fmt` formats, and `zysu help` lists the rest.

The compiler writes the name `SUZYS2` in the header of every program it makes, or in a
note of the file on Linux with glibc. It is only a mark and does not affect the program.

- [`examples/tour.sz`](examples/tour.sz) shows most of the syntax in one file.
- [`examples/web_server.sz`](examples/web_server.sz) is a small web server.
- [`GUIDE.md`](GUIDE.md) has constants, tests, packages, the standard library and time zones.

## What is in this repository

| Folder | |
|---|---|
| `compiler/src` | the compiler, in zysu |
| `std/src` | the standard library, in zysu |
| `editor` | the language server, in zysu, and the files for Zed and TextMate |
| `tools` | the scripts that `make` needs, and the C++ bridge to LLVM |
| `third_party` | BoringSSL, and the licenses of third-party code |

The test suites and benchmarks are kept apart and are not here.

## License

Apache 2.0, in [LICENSE](LICENSE). Code and data from others keep their own licenses, in
[THIRD_PARTY.md](THIRD_PARTY.md).
