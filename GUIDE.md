# A guide to zysu

What the [README](README.md) leaves out. [`examples/tour.sz`](examples/tour.sz) shows the syntax.

## Release and debug

`zysu build`, `zysu run` and `zysu test` make a release program. With `--debug` they make
one that compiles sooner and runs slower. `profile` under `[build]` in `zysu.toml` sets
the default, and the command line wins over it.

## Constants

A `const` is known when the program is compiled, and never changes. Its type is
always written. Numbers, texts, lists, maps, records and patterns can be one:

```elixir
from std.regex import { Regex }

mod Main do
  const hour: Int = 60 * 60
  const plans: %{String => Int} = %{"free" => 1, "team" => 10}
  const phone: Regex = Regex.of(r"^\d{3}-\d{4}$")

  pub fn main(args: [String]) :: :ok do
    print("#{hour} #{Map.get(plans, "team")} #{Regex.inside?(phone, "555-1234")}")
  end
end
```

It prints `3600 10 true`, and none of it is computed when the program runs. A
pattern that is wrong does not compile. A `const` may call the functions of its own
project that only compute, and in another package the ones that are a `compile fn`.

## Tests

The tests of a project are in the folder `tests/`, and `zysu test` finds and runs all of them:

```elixir
from std.test import { Test }

mod PriceTest do
  test "ten percent off" do
    assert Price.discount(200, 10) == 180
  end

  @Test.limit(30000)
  @Test.tag("database")
  test "a thousand orders are kept" do
    assert List.length(Orders.add_many(1000)) == 1000
  end

  test "a negative price breaks" do
    case Price.discount(-1, 10) do
      _ -> Test.fail("it did not break")
      exception :bad_price -> :ok
    end
  end
end
```

Each one runs in a process of its own, for 10 s at most, and one that breaks
fails alone. When a comparison is false, the report has the value under each
side:

```
 FAIL ten percent off                                        tests/price_test.sz:5

     4 │ test "ten percent off" do
     5 │   assert Price.discount(200, 10) == 180
       │          ───────────────────────
       │          190
```

`zysu test tests/price_test.sz:4` runs one test, `tests/shop` a folder,
`-k WORD` the ones with that word in the name, and `--only database` a group.
`-v` has a line for each.
`@Test.skip("why")` leaves one out, and the report says why. The command fails
when a test does, and when memory leaks. `zysu build` leaves the tests out of the
program.

## Packages

A project lists its libraries in `zysu.toml`: from the registry by name, from
a git repository, or from a folder. `money` and `shop` are only examples:

```toml
[dependencies]
money = "1.2"

[dependencies.shop]
path = "../shop"
```

The [registry](https://github.com/zysu-lang/registry) is still empty, so for now a library
comes from a git repository or a folder.

`zysu build` downloads what is missing and writes the exact versions in
`zysu.lock`. The other commands are `search`, `add`, `remove`, `update`,
`tree`, `fetch` and `publish`.

## Standard library

| Package | What it has |
|---|---|
| `std.collections` | lists, maps, arrays |
| `std.text` | strings, binaries, Base64, hexadecimal, JSON, TOML, UUID |
| `std.time` | dates, times of the day, timestamps and intervals, as PostgreSQL has them, and time zones |
| `std.crypto` | SHA-256, SHA-384, SHA-512, BLAKE3, HMAC, PBKDF2, scrypt, comparing secrets, encrypting data and files, signatures (RSA with SHA-256, Ed25519) |
| `std.regex` | regular expressions in linear time: match, find all, replace and split |
| `std.codec` | `Encode` and `Decode`, to read and write your own types |
| `std.numbers` | floats, bits, fixed-width integers, exact decimals |
| `std.io` | console, files |
| `std.os` | processes, tasks, supervisors, `GenServer`, counters, system processes, clock |
| `std.test` | what a test of `zysu test` calls |
| `std.net` | TCP, UDP, TLS, DNS, HTTP/1.1, HTTP/2, HTTP/3, QUIC |

With `derive Decode`, a type says what a file can have, and there is no code for
each field. `@toml` and `@json` change how a field is written:

```elixir
from std.codec import { Decode, DecodeError }
from std.text import { Toml }

mod Server do
  @toml(deny_unknown)
  pub struct
    @toml(name: "host")
    address: String,
    port: Int = 80
  derive Decode
end

pub fn main(args: [String]) :: :ok do
  case Toml.decode(Server, "host = \"localhost\"\nport = \"http\"\n") do
    {:ok, server} -> print("#{server.address}:#{server.port}")
    {:error, e} -> print(DecodeError.show(e))
  end
end
```

It prints `port: expected an integer, found a string (line 2)`. `e.reason` has
the same as data, such as `{:expected, "an integer", "a string"}`, for a program
that tells it in another way.

## Time zones

`Zone.find("America/Sao_Paulo")` gives the clocks of a place, with summer time and
the changes of the past. A time that clocks showed twice, or never, is an answer of
its own, and the program says which instant it wants:

```elixir
from std.time import { Timestamp, Zone, ZoneError }

pub fn main(args: [String]) :: :ok do
  let local = Timestamp.parse("2018-11-04T00:30")

  case Zone.find("America/Sao_Paulo") do
    {:ok, zone} when local != nil ->
      case Zone.instants(zone, local) do
        {:one, at} -> print(Zone.show(zone, at))
        {:twice, first, second} -> print("#{Zone.show(zone, first)} or #{Zone.show(zone, second)}")
        {:skipped, _, later} -> print("no clock showed it; then it was #{Zone.show(zone, later)}")
      end

    {:error, why} -> print(ZoneError.show(why))
    _ -> print("not a time")
  end
end
```

The program says `no clock showed it; then it was 2018-11-04T01:30:00-02:00[America/Sao_Paulo]`.

| Call | Where the rules come from | In the program |
|---|---|---|
| `Zone.find(name)` | the system, or what the variable `ZYSU_ZONES` says: `system`, `embedded` or the path of a folder | the table, some 230 KB |
| `Zone.system(name)` | `/usr/share/zoneinfo`, or `folder:`; no variable changes it | no table |
| `Zone.embedded(name)` | the table of `Zone.embedded_version()`; no variable changes it | the table |

The package `tzdata` of the system keeps its rules up to date. Some containers, such as
Alpine and Ubuntu, do not have it: then the answer is `{:error, :no_folder}`, and the
table is never used silently. The table is only as new as
the zysu that compiled the program.
