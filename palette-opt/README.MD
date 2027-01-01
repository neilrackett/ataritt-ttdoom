palette-opt
===========

Two utilities that calculate color mixing weights for STDOOM's 16 colors.
`mix16` makes the ones it uses; `palette-opt` is the original.

mix16
=====

Prints `subset_lorez` and `mix_weights_lorez` for `src/atari_c2p.c`: a table
for an ST and one for an STE, which show the same 16 colors differently.
Each of DOOM's 256 colors is a mix of up to three of the 16. What it weighs up
is in the comment at the top of `mix16.c`.

To try another color, change `subset` in `mix16.c` (its numbers are PLAYPAL's;
black stays first and the rest go from dark to light), then

    make mix16
    ./mix16

and paste what it prints over the two tables in `src/atari_c2p.c`.

palette-opt
===========

This is the original utility for calculating color mixing weights in STDOOM.
It assumes a hard-coded 256 color palette (DOOM's PLAYPAL) and a hard-coded subset of 16 of these colors.
It then performs an exhaustive search for ho to best mix the 256 original colors using a weighted sum of the 16 subset-colors.
It does so according to a hard-coded distance metric that takes into account

- the human eye's higher sensitivity to brightness variation than to color variation
- the sum of distances of each chosen subset-color to the target color, thereby keeping the dithering somewhat limited.

How to compile
==============
Just type `make`

How to run
==========
Just type `./palette-opt`

