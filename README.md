# Cartograph

Maps for Windows 10 Mobile and other UWP devices, from build 10240 on.

- `src/Cartograph.Maps`: the map control, a Windows Runtime component. `core` holds everything that needs no Windows: reading vector tiles, shapes, style, view and names.
- `src/Cartograph.App`: an app around it. `Chrome` is all that lies on the map; `ChromeXaml.h` is its look.
- `tests`: `core_tests.cpp` tests the core, `Gpx.cpp` and `Points.cpp` with any C++20 compiler in a few seconds, on your own machine; `run-app.ps1` is the short start-up check on the build machine.

GitHub Actions builds `Cartograph.appxbundle` for ARM64 and x64 and, beside it, `Cartograph-32bit.appxbundle` for ARM32 (the Lumias) and x86; nothing is needed on your own computer. Started by hand, the Build workflow makes one bundle for all four.

The app keeps the logs of its last 8 runs. After a crash it opens with the log instead of the map. `build/bundle.ps1` keeps the symbols.

## The control

```xml
<maps:MapView xmlns:maps="using:Cartograph.Maps" CartoKey="..." IsDark="True" />
```

`SetView(latitude, longitude, zoom, bearing, pitch)` moves the map, and `MoveTo` does so smoothly. `ViewChanged`, `Place` and `Region` say where it is, and `CreditMargin` keeps its credit clear of your own controls. With the user's own CARTO key it shows CARTO's basemap, else OpenFreeMap. Never commit a key.

One finger moves the map, two zoom and turn it, two fingers side by side that slide up or down tilt it, and a double tap zooms in. Tilted and close, the buildings stand up, except on phones with Direct3D level 9_3 and while the battery saver is on.

A tap on a place raises `SpotTapped`, a finger that stays or the right button `SpotHeld`. `Highlighted` brings out one category of places. `CarRunsOn` leaves only the stations that fit to the user's car, and `ShowPrices` writes above them what the app found out. `GetDetailsAsync` and `GetMoreAsync` tell what a region knows about a place; `ShowPin`, `ShowLine` and `ShowLocation` mark places. `SearchAsync` looks through the names of all tiles of the last 30 days, without the network; they are kept in `LocalCache\names.bin`, on the device only.

Regions for use without the network: `DownloadRegionAsync(name, south, west, north, east)` loads every tile of an area into one file in `LocalState\regions`; `Regions` and `RegionsChanged` tell how far it is. The map draws from these files first. OpenFreeMap allows 3,000 tiles in one download. Set `KeyAllowsOffline` only for a CARTO key whose terms permit offline use; the public ones do not.

Ready-made regions add every town, address and place: `GetRegionOffersAsync` lists them, `InstallRegionAsync(id)` loads one with the map along its border. `SearchAsync` then finds all of it without the network, and `GetDetailsAsync` gives a place's address, hours, phone and website. The workflow "Regions" makes them from OpenStreetMap when someone starts it; a new region is one more line in `regions/regions.txt`.

They hold the roads too: `FindRouteAsync` gives the fastest way by car, by bike or on foot with its turns, without the network and across regions that touch, and `ShowRoutes` draws it with its alternatives.

Public transport: `GetDeparturesAsync` tells what leaves a stop, `FindConnectionsAsync` finds ways with their walks, and `ShowConnection` draws one. With a network, [Transitous](https://transitous.org) answers, which knows delays; it serves only open source without commerce and wants a visible link to [its sources](https://transitous.org/sources). Without one, the timetables do that come with the regions. The workflow "Timetables" makes them every Monday from the data of [DELFI e.V.](https://www.delfi.de) (CC BY 4.0). Where there is a timetable, the map takes its stops from there: one place for each station, with one name. `UsesLiveTransport` turns Transitous off.

The app opens `geo:`, `ms-drive-to:` and `ms-walk-to:` links from other apps, and its search reads coordinates and the links of other maps (`Points.h`). A saved place can be a tile on Start.

The app's own search goes online only when asked to, by its last row or by Enter when nothing was found here: the words and the rough middle of the map then go to [Photon](https://photon.komoot.io), which komoot runs for occasional searches.

Tracks: `ShowTracks` draws where someone went. The app records them, also with the screen off, and opens, saves and shares `.gpx` files; `Gpx.h` reads and writes the format. They are in `LocalState\tracks`.

Turn by turn: `Guidance` turns each position into the next step, what is left and when to speak; `Guide` moves the map along, tilted and turned, and `EndGuide` stops that. `AvoidsCarto` leaves CARTO's tiles out meanwhile, because its public terms forbid navigation in vehicles.

## License

MIT, see `LICENSE`. Map data, timetables and the code below have their own.

## Third party

[earcut.hpp](https://github.com/mapbox/earcut.hpp) (ISC), in `src/Cartograph.Maps/third_party`.
