# Notes on the solution

**The visitor pattern, without the hierarchy.** The classic visitor needs an `accept` method in
every element class and a visitor interface with one method per class. `std::variant` and
`std::visit` give the same double dispatch on a closed set of types with neither: the
alternatives are plain structs.

**Exhaustive by construction.** `std::visit` requires the visitor to be callable with every
alternative. With an overload set of lambdas, a new alternative without a lambda is a compile
error at every `visit`. The `holds_alternative` chain compiles happily and answers "unknown".

**`Overloaded`.** A struct that inherits from every lambda and brings all their `operator()`s into
one overload set. Since C++20 it needs no deduction guide.

**`if constexpr` as the other style.** `describe` uses one generic lambda and `if constexpr` on the
type. It is shorter for small cases, but its last `else` takes every type not named before it.
Here a new type fails to compile only by luck, because that branch reads `q.channel`. Prefer the
overload set where a missed case matters.

**When not to.** A variant is for a closed set the code owns. A set that plug-ins extend wants an
interface (Exercise F6.1).
