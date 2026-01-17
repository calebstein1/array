# Array

Have you ever wanted arrays in POSIX sh and didn't want to use Bash or Zsh?

Well now, with the help of my 5am code, you can!

Array supports the following operations:
- `array create <array_name>`
- `array push <array_name> <value>`
- `array get <array_name> <index>`
- `array len <array_name>`
 
`array set` is still in the works.

Unlike Bash arrays, these ones persist to disk and so can be used across shell sessions until your OS dumps the temp files.
Pretty cool, huh?
