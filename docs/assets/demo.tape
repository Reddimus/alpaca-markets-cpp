# VHS terminal demo for alpaca-markets-cpp (100% offline sample mode, no credentials)
Output docs/assets/demo.gif

Set Shell "bash"
Set FontSize 14
Set Width 960
Set Height 460
Set Padding 18
Set Theme "Catppuccin Mocha"
Set TypingSpeed 40ms

Hide
Type 'export PS1="$ "'
Enter
Type 'export PATH="$PWD/build/apps:$PATH"'
Enter
Type 'clear'
Enter
Sleep 400ms
Show

Type "alpaca-cli --version"
Enter
Sleep 900ms

Type "alpaca-cli --sample"
Enter
Sleep 2400ms

Type "alpaca-cli --sample --json"
Enter
Sleep 1800ms

Type "alpaca-cli --help"
Enter
Sleep 2200ms
