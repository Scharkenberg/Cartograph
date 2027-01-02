# Cartograph

Maps for Windows 10 Mobile and other UWP devices, from build 10240 on.

| Folder | What is in it |
|---|---|
| `src/Cartograph.Maps` | The map control, a Windows Runtime component. `core` needs no Windows: tiles, style, names, regions, routes, timetables. |
| `src/Cartograph.App` | The app. `Chrome` is all that lies on the map, `ChromeXaml.h` its look. |
| `regions` | Makes the offline regions and timetables. |
| `tests` | `core_tests.cpp` takes seconds with any C++20 compiler; `run-app.ps1` is the start-up check on the build machine. |

## Building

GitHub Actions builds `Cartograph.appxbundle` (ARM64, x64) and `Cartograph-32bit.appxbundle` (ARM32 for the Lumias, x86) with each push. Started by hand, the workflow Build makes one bundle for all four. Three others start by hand:

- Pictures: runs a build with launch arguments (see `main.cpp`) and prints its log and pictures.
- Regions: makes the regions in `regions/regions.txt` from OpenStreetMap.
- Timetables: makes the timetables; it also runs every Monday.

The app keeps the logs of its last 8 runs, and opens with the log after a crash. Opening the log in the settings also notes what the device has and lacks (`DeviceCheck.cpp`). Never commit a key.

## The control

```xml
<maps:MapView xmlns:maps="using:Cartograph.Maps" CartoKey="..." IsDark="True" />
```

`MapView.idl` lists all of it. In short:

- **Map**: `SetView` and `MoveTo` move it, and `ViewChanged` tells where it is. With the user's CARTO key it shows CARTO's basemap, else OpenFreeMap. Tilted and close, the buildings stand up, except with Direct3D level 9_3 and on battery saver.
- **Places**: `SpotTapped` and `SpotHeld` tell what was touched, `Highlighted` brings out a category, `SearchAsync` finds names without the network, and `GetDetailsAsync` tells more.
- **Regions**: `DownloadRegionAsync` keeps the map of an area, at most 3,000 tiles with OpenFreeMap. `InstallRegionAsync` loads a ready-made region with every address, place and road. Both are in `LocalState\regions` and are drawn before the network is asked. Set `KeyAllowsOffline` only for a CARTO key whose terms permit it; the public ones do not.
- **Routes**: `FindRouteAsync` works in installed regions, also across those that touch, and `ShowRoutes` draws the result with its alternatives.
- **Public transport**: `GetDeparturesAsync` and `FindConnectionsAsync` ask Transitous, and without it the timetables that come with the regions. `UsesLiveTransport` turns Transitous off. A chosen connection can remind its user to leave, change and get off: notifications that Windows holds (`Reminders.h`).
- **Navigation**: `Guidance` turns positions into steps and tells the speed limit, `Guide` moves the map along. `AvoidsCarto` leaves CARTO's tiles out meanwhile, as its public terms forbid navigation in vehicles.
- **Tracks**: `ShowTracks` draws them. The app records them as `.gpx` files in `LocalState\tracks`.

## Links and files

The app opens `geo:`, `ms-drive-to:` and `ms-walk-to:` links; the start of such a route stays empty. Any place can be a tile on Start. The app's own tile and those of saved stops tell the next departures from the timetable on the device, else where the car is (`StartTiles.h`). The search also reads coordinates and links of other maps (`Points.h`). Saved places go to a `.gpx` file and come back from one (`Gpx.h`).

## Services

| Service | For | Its terms |
|---|---|---|
| [OpenFreeMap](https://openfreemap.org), CARTO | Map | CARTO needs the user's own key |
| [Transitous](https://transitous.org) | Departures and connections with delays | Open source without commerce, and a visible link to [its sources](https://transitous.org/sources) |
| [DELFI e.V.](https://www.delfi.de) | Timetables | CC BY 4.0 |
| [Photon](https://photon.komoot.io) | Search, only when asked to; gets the words and the rough middle of the map | Occasional searches |
| [Tankerkönig](https://creativecommons.tankerkoenig.de) | Fuel prices in Germany | The user's own key, at most one request a minute |
| [prix-carburants.gouv.fr](https://www.prix-carburants.gouv.fr), [goriva.si](https://goriva.si) | Fuel prices in France and Slovenia | Open services |

## License

MIT, see `LICENSE`. Map data, timetables and [earcut.hpp](https://github.com/mapbox/earcut.hpp) (ISC, in `src/Cartograph.Maps/third_party`) have their own.
