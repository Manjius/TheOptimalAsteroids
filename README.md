# C++ Mobile Game Skeleton

Blank Android C++ game shell you can open in Android Studio and run on a phone.
The game screen is a fixed 256 x 256 square where each pixel is one bit:
`0` is black and `1` is white.

## What is inside

- A native Android app using `android.app.NativeActivity`
- A C++ game loop
- A packed 1-bit C++ framebuffer
- An OpenGL ES 3 shader that reads packed bits directly
- A portrait layout with an empty top margin, square game area, and bottom controls
- A tiny particle-world layer with a ship, bullets, and four wrapping asteroids
- An occupancy collision map that marks overlapping particles once per game update
- Concurrent asteroid split detection that only scans asteroids after a collision damages them

## Test on an Android phone

1. Open this folder in Android Studio.
2. In SDK Manager, install:
   - Android SDK Platform 35
   - Android NDK Side by side
   - CMake
3. Enable Developer Options and USB debugging on your phone.
4. Plug in the phone.
5. Press Run in Android Studio.

You should see a black screen with a small white ship, four clumpy asteroids, and visible bottom controls.
The controls use a simple D-pad layout:

```text
[       ] [       ] [       ] [ fire  ] [spread ]
[       ] [       ] [  up   ] [       ] [       ]
[       ] [ left  ] [ down  ] [ right ] [       ]
```

Pressed controls fill white and show a black icon. Holding either weapon keeps shooting with a small gap between volleys.

## Change The Simulation

Start here:

```text
app/src/main/cpp/world/World.cpp
```

The first ship is created in `World::create_ship()`.
The starter asteroids are created in the `World::World()` constructor.
Asteroid shape generation lives in `World::create_asteroid()`.
Movement constants are at the top of that file:

```cpp
kAccelerationPerTick
kMaxVelocity
kBulletVelocityY
kAsteroidMovePeriod
kFireCooldownTicks
kScatterFireCooldownTicks
kMinimumAsteroidChunkParticles
kMaxConcurrentSplitJobs
```

`kMinimumAsteroidChunkParticles` is currently `5`, so asteroid chunks of `4` particles or fewer disappear.
`kMaxConcurrentSplitJobs` caps how many asteroid split checks run at the same time.

The final screen is still just a 256 x 256 bit grid. World drawing eventually calls:

```cpp
screen.set_pixel(x, y, true);
```

Coordinates are always inside the 256 x 256 game square:

```text
x: 0..255
y: 0..255
```

## Command line build

If you have Gradle, Android SDK, NDK, and CMake configured:

```powershell
.\gradlew.bat :app:assembleDebug
adb install -r app\build\outputs\apk\debug\app-debug.apk
```

## Project layout

```text
app/src/main/cpp/platform/AndroidApp.cpp     Android lifecycle and square layout
app/src/main/cpp/render/BitScreenRenderer.*  OpenGL shader renderer
app/src/main/cpp/game/BitScreen.*            Packed 1-bit screen memory
app/src/main/cpp/game/Game.*                 Game coordinator
app/src/main/cpp/game/GameInput.hpp          Current touch/control state
app/src/main/cpp/world/World.*               Particle groups, movement, bullets, asteroid collision
app/src/main/cpp/world/ParticleGroup.hpp     Group identity, position, velocity
app/src/main/cpp/world/Particle.hpp          One local voxel inside a group
```
