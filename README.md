Throwaway code for a throwaway game engine

stb is sourced as a submodule. Be sure to `git clone --recursive` as you
clone this repo, or if you already have,
`git submodule update --init --recursive`.

External dependencies include: `openal-soft`. Windows users will need
to acquire [a binary release](https://openal-soft.org/) from the website.
The zip file shouild be unzipped to `./contrib/openal-soft`, and you'll
need to copy the dll to the same directory as executable.

```
$ gcc -o nob nob.c
$ ./nob (debug|release) (linux|win)
# Windows problems...
$ cp ./contrib/openal-soft/bin/Win64/soft_oal.dll ./OpenAL32.dll
```

<img src="./docres/2026-09-21-155056_1916x1041_scrot.png">
