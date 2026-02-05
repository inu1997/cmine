# cmine
## What is it?
A simple mine sweeper game written in C with proper text output optimizing which is avoid spamming printf to refresh the whole screen.

So that the text screen won't flick... Giving some better visual comfortableness...

## You can ...
* Read help by giving ```-h``` parameter first.
* Customize the game board size(number of rows and columns).
* Customize how many lives you want(how many times you can open the squares with hidden mines).
* Customize the number of mines(by giving the percentage rate of mines/board size).

## Controls
* Arrow keys: move the cursor around
* Z: Open the covered square/open the covered unflagged squares around the square with number.
* X: Set flags on the square.
* Q: Quit the game.

## It also come with several features like ...
* Bold text while the number of flags matches the number of that square.

  You can press ```Z``` on that number square to open the rest of covered square at once!

* Dim text while the number of flags matches the number of that square and there is no more covered squares around.

  You don't have to think about the areas that do not matter any more!

## How do I start?
run
```
make
```

and then
```
./cmine
```
And now you can have fun!
