# CLua Syntax
CLua's syntax and typo is almost the same as Lua and LuaJIT syntax, but here you must specify more. Down here are some overrides that should be accepted...

## Basics
As Lua or LuaJIT, this has the same syntax.<br>
Like this:<br>
`if, while, do, end, for, in, else, elseif, function, and, or, not and many more`<br> 
You can use ';' after every line so it will be better for the JIT. (Optional)
### Calling functions
Printing a plain text 'Hello world' to the terminal
```lua
hellothing = "Hello world!";
print(hellothing)
```


### If-case
This frame of code should not print a plain string as the statement remains false.
```lua
local statement = false;
if statement then
	print("Should not print this text");
end
```
`if` keyword only sees if the statement is more than 0 `(nil)`.

### Table
Table syntax is the same as in Lua, but for lookups might be different.<br>
Imagine this table:
```lua
toLook = {
	"elementForArr0",
	"elementForArr1",
	elementForLook0 = "Hello there!",
	elementForLook1 = "Not hello there",
}
```
We wan't to see what's the element in array slot 1, so we look for it:
```lua
local element = toLook[integer 1];
```
We use `[integer X]` to look into the array, so X is a integer or rounded float/double.<br>
So now we wan't to see what's in elementForLook0, so theres two methods:<br>
`toLook.elementForLook0`: Method 1<br>
`toLook[stringT "elementForLook0"]`: Method 2<br>
You can see a element by their string index using `[stringT X]`, so X is a string.<br>
Usage example at: [cluatest.lua](../cluatest.lua)

### Returning value
You can use `return` keyword in a function for data, but this allows one data per return, not multiple as:<br>
`return var1, var2, var3`: Not allowed.<br>
`return var1`: Allowed.<br>
