# The browser OS as modules (a test fixture)

## os
Provides: openOs(page)
Check: unit tests and a drive step
Size: 1200
Split: write - one file, one check

## os.shell
Provides: createShell(page)
Check: unit tests and a drive step
Size: 1200
Split: write - one file, one check

## os.shell.windows
Provides: openWindow(app) -> window
Check: unit tests and a drive step
Size: 1200
Split: write - one file, one check

## os.shell.drag
Provides: makeDraggable(window)
Needs: os.shell.windows
Observable: dragging a title bar moves the window
Check: unit tests and a drive step
Size: 1200
Split: write - one file, one check

## os.shell.taskbar
Provides: addTaskbar(page, apps)
Needs: os.shell.windows
Check: unit tests and a drive step
Size: 1200
Split: write - one file, one check

## os.shell.reopen
Provides: reopen(app)
Needs: os.shell.windows
Observable: a closed and reopened application shows its content again
Check: unit tests and a drive step
Size: 1200
Split: write - one file, one check

## os.wallpaper
Provides: startWallpaper(canvas)
Check: unit tests and a drive step
Size: 1200
Split: write - one file, one check

## os.special
Provides: createSpecialApp()
Check: unit tests and a drive step
Size: 1200
Split: write - one file, one check

## os.games
Provides: listGames()
Check: unit tests and a drive step
Size: 1200
Split: write - one file, one check

## os.games.racer
Provides: createRacer(canvas)
Check: unit tests and a drive step
Size: 1200
Split: write - one file, one check

## os.games.racer.vehicle
Car physics: speed, steering, friction and collisions.
Provides: createCar(spec) -> car; step(car, input, dtSeconds, world) -> car
Needs: os.games.racer.world
Observable: holding Up raises speed; releasing it lets speed fall to 0 within 5 s
Observable: steering turns the car only while it moves
Covers: R2
Check: unit tests on step()
Size: 1800
Split: write - one file, one check
The car is a plain object {x, y, heading, speed}.

## os.games.racer.world
Provides: createCity(seed) -> world
Check: unit tests and a drive step
Size: 1200
Split: write - one file, one check

## os.games.racer.camera
Provides: follow(car) -> view
Needs: os.games.racer.vehicle
Check: unit tests and a drive step
Size: 1200
Split: write - one file, one check

## os.games.racer.render
Provides: draw(context, world, car, view)
Needs: os.games.racer.world, os.games.racer.camera
Check: unit tests and a drive step
Size: 1200
Split: write - one file, one check

## os.games.racer.input
Provides: readKeys(page) -> input
Check: unit tests and a drive step
Size: 1200
Split: write - one file, one check

## os.games.racer.hud
Provides: drawHud(context, car)
Needs: os.games.racer.vehicle
Check: unit tests and a drive step
Size: 1200
Split: write - one file, one check

## os.games.racer.loop
Provides: start(canvas)
Needs: os.games.racer.render, os.games.racer.input, os.games.racer.hud
Check: unit tests and a drive step
Size: 1200
Split: write - one file, one check

## os.games.second
Provides: createSecondGame(canvas)
Check: unit tests and a drive step
Size: 1200
Split: write - one file, one check

## os.page
Provides: the one-file page
Needs: os.shell, os.wallpaper, os.special, os.games
Observable: every application opens from the taskbar
Check: unit tests and a drive step
Size: 1200
Split: write - one file, one check
