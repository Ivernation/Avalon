# Avalon
A 2D game where boy travels through different obstacles and terrain drawn to what's at the end

very mysterious I know Avalon was inspired by another game I was building called
Enigma but as Avalon grew it started to become its own thing — not to sound like I've been doing
game development for 10 years I've been doing it maybe a week, which I know is questionable considering my earlier statement

The game is basically just where a boy with a very dull sword aparenly completes obstacles to get to the end.
Ther are all sorts of obstacles that will take minutes at most plus a couple deaths probably to complete
things like zombies bosses lave spiks and not so frienly NPCs.

The game is mainly designed to *scare* the user but I dont really know it will be all that scary in reality.
After forming an emotional bond with the game, I'm trying my best to make it look as nice as possible there might still be texture and items that do not look or fit in all that well but with time I will change them for better ones

 before I continue I want toto make a few things clear: **I did not make any of the assets**
 I'm not that good with drawing :o The environment music and png/gif assets where not made by me I simply got
 from online websites. All the assets where listed **royalty free** so ther's no implication there
 but I want to provide credit to the artist for the backround music

 ### C418
 **[~cat] [~Aria Math]**

 ### Be Still the Earth & We Dream of Eden
 **[~soma]**

 ### Simon Folwar
 **[~Skylight]**

 I made sure all the songs had permission from the artist to use as I'm using them now for Avalon not direct permission but from each songs licens

 ## AI
 I want to be honest for this project I used ai to generate asset png's explain how the code worked as I was using a c++ library that didn't have an up-to-date tutorial — or at least not one I could find. That's about its extent, but I wanted to be transparent

![Avalon Gameplay Screenshot](images/Screenshot%202026-12-20%20004542.png)

 The game uses a custom c++ engine powered by SFML, with terrain, objects, NPCs and other world elements loaded through external level.txt files, or, a file. The txt files simply tell the game where every object goes using a system, I decided to call the norg system :| It's also why my Hackatime says I spend most of my time writing text.
 
Players can move, jump, fight enemies, interact with objects, collect items and use abilities such as dashing that come from the player's animation png. NPCs have configurable health, movement speed, damage and AI behaviours that I tinker in the txt files. The world includes checkpoints and a respawn system. The engine supports animated sprites, environmental textures, background music and sound effects that were not easy to implement by the way. The game's terrain system loads nearby sections of the map to keep it *anti-laggy*, which means *we* can explore large levels without loading the entire world at once. Most gameplay elements are managed independently, meaning it's possible to expand levels, introduce new objects and adjust gameplay mechanics without rebuilding the entire game from scratch.

## How to run
It's not too complicated, just follow these steps. The game is an exe file that's only made for 64-bit Windows

### | ~1 ~|
do not use any files in this repository instead visit the latest [release](https://github.com/Ivernation/Avalon/releases/tag/v0.1.0) for Avalon and download Avalon-Windows.zip 
 
### |~ 2 ~|
Extract the .zip file and open it. Inside you should find the source code for Avalon, plus the Avalon environment which is in a subfolder named [Avalon~evn]

### | ~3 ~|
Open [Avalon~evn] inside you'll find the games source code, dependencies and the executable itself.

### |~ 4 ~|
Launch Avalon by double left clicking the Avalon.exe file which should open the game :D




 
