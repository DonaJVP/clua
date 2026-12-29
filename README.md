# CLua
![Clua logo](/docs/clua.png "CLua")<br>
A little library and program which compiles lua code a direct machine code.
Made specifically for functions. This can export lua functions to executable CPP/C functions.
To: <code>casted_lua_func(RDI(uint64_t), RSI(uint64_t), uint64_t*);</code>
from: <code>lua_func(string1, string2, bool1, bool2, integer1, integer2)</code>
This is on a developing state, so expect bugs or crashes in final functions nor unions.
## API
This is like the PUC Lua api, with some adds of LuaJIT.
Helpers:<br>
```CLUA::makeV(uint64_t, CLUA::TYPE) -> CLUA::VALUE```<br>
```CLUA::makeV_D(double) -> CLUA::VALUE```<br>
```CLUA::getVtype(CLUA::VALUE) -> CLUA::TYPE```<br>
```CLUA::getVdata(CLUA::VALUE) -> uint64_t```<br>
```CLUA::isVdouble(CLUA::VALUE) -> bool```<br>
~~```getLuaTypeString(LuaType) -> std::string```~~<br>
More on [usage](docs/)

## Basic syntax for CLua
### File: cluatest.lua
```lua
-- Function
print("Hello world!");
_CLUA@CTFUNCSEARCH print("Hello world from instant execution!")

-- Var declarations
local variable = "Hello there!"
print(variable);

-- Table lookups
local exampletable = {
  "hey!",
  theHey = "Heyy!"
}
print(exampletable[integer 1]); -- Hey!
print(exampletable[stringT "theHey"]); -- Heyy!
```
## Setup
Download this repository and unpack where do you want to use it..
### Build
```bash
$ cmake .
```
### Compile
```bash
$ make -j$(nproc)
```

### Use
```bash
$ build/clua --loadfile cluatest.lua
```

## Warnings about this language
This proyect aren't finished yet, so expect some nasty bugs everywhere (As random SIGSEGV if code aren't written properly)... Some like this:
```lua
-- Let's suppose of a table named tocrash
print(tocrash[string 2]); -- string and integer not allowed, might throw errors or even a SIGSEGV
```
