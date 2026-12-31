#include "GroundSources.h"

using namespace ZNFramework;

namespace
{
    using Outline = TileSource::Outline;

    Outline Box(double west, double south, double east, double north)
    {
        return { { west, south }, { east, south }, { east, north }, { west, north } };
    }

    // Around the islands, without the countries next to them.
    std::vector<Outline> Japan()
    {
        return { Box(122.9, 24.0, 131.4, 30.0), Box(128.3, 30.0, 132.2, 34.8), Box(132.2, 32.0, 141.0, 35.0), Box(132.0, 35.0, 141.2, 36.5),
                 Box(135.8, 36.5, 141.8, 38.0), Box(138.1, 38.0, 142.2, 41.6), Box(139.2, 41.6, 145.4, 45.6), Box(145.4, 43.1, 145.9, 43.45),
                 Box(141.9, 26.5, 142.4, 27.8) };
    }

    // The server has pictures of the neighbours too, but coarser ones.
    std::vector<Outline> Switzerland()
    {
        return { {
            { 5.97, 46.14 }, { 6.14, 46.14 }, { 6.31, 46.25 }, { 6.25, 46.31 }, { 6.50, 46.43 }, { 6.80, 46.43 }, { 6.81, 46.38 }, { 6.86, 46.28 },
            { 6.79, 46.13 }, { 6.90, 46.05 }, { 7.04, 45.92 }, { 7.17, 45.87 }, { 7.38, 45.90 }, { 7.66, 45.98 }, { 7.87, 45.93 }, { 8.02, 46.01 },
            { 8.15, 46.15 }, { 8.09, 46.26 }, { 8.30, 46.40 }, { 8.45, 46.46 }, { 8.44, 46.30 }, { 8.61, 46.12 }, { 8.72, 46.10 }, { 8.85, 46.07 },
            { 8.80, 45.99 }, { 8.91, 45.83 }, { 9.04, 45.82 }, { 9.08, 45.90 }, { 9.03, 45.99 }, { 9.25, 46.23 }, { 9.30, 46.49 }, { 9.45, 46.49 },
            { 9.46, 46.38 }, { 9.63, 46.29 }, { 9.72, 46.30 }, { 9.95, 46.37 }, { 10.06, 46.23 }, { 10.17, 46.25 }, { 10.14, 46.40 }, { 10.05, 46.54 },
            { 10.28, 46.55 }, { 10.48, 46.55 }, { 10.48, 46.62 }, { 10.40, 46.64 }, { 10.47, 46.86 }, { 10.39, 47.00 }, { 10.11, 46.84 }, { 9.88, 46.93 },
            { 9.88, 47.01 }, { 9.63, 47.06 }, { 9.63, 47.13 }, { 9.53, 47.27 }, { 9.65, 47.37 }, { 9.65, 47.45 }, { 9.56, 47.49 }, { 9.26, 47.65 },
            { 9.18, 47.65 }, { 8.88, 47.65 }, { 8.80, 47.73 }, { 8.66, 47.79 }, { 8.57, 47.79 }, { 8.42, 47.67 }, { 8.60, 47.64 }, { 8.55, 47.59 },
            { 8.30, 47.60 }, { 8.00, 47.55 }, { 7.68, 47.54 }, { 7.61, 47.58 }, { 7.50, 47.54 }, { 7.45, 47.47 }, { 7.25, 47.42 }, { 7.18, 47.49 },
            { 7.00, 47.49 }, { 6.94, 47.36 }, { 7.04, 47.33 }, { 6.87, 47.17 }, { 6.70, 47.04 }, { 6.46, 46.93 }, { 6.43, 46.76 }, { 6.12, 46.58 },
            { 6.14, 46.53 }, { 6.07, 46.41 }, { 6.16, 46.37 }, { 6.12, 46.25 }, { 5.97, 46.21 } } };
    }

    // Not Alaska: much of it is lent by a company.
    std::vector<Outline> UnitedStates()
    {
        return { { { -124.9, 24.4 }, { -66.8, 24.4 }, { -66.8, 47.6 }, { -82.0, 46.6 }, { -89.0, 48.4 }, { -95.3, 49.5 }, { -124.9, 49.05 } },
                 Box(-160.4, 18.8, -154.7, 22.3), Box(-67.4, 17.6, -64.5, 18.6) };
    }
}

std::vector<TileSource> GroundSources(const std::filesystem::path& folder)
{
    // The satellite's are free for anything but business, about 10 m a pixel at zoom 14. The credits have to
    // be on the screen. A plane's kept pictures are fetched again after a while: they are replaced by newer ones.
    constexpr uint32 kFirst = 15;
    constexpr int kDays = 180;
    return {
        { "https://tiles.maps.eox.at/wmts/1.0.0/s2cloudless-2025_3857/default/g/{z}/{y}/{x}.jpg", folder / L"s2cloudless-2025", 14, 0, {},
          "Ground: EOxCloudless https://cloudless.eox.at by EOX IT Services GmbH (Contains modified Copernicus Sentinel data 2025), CC BY-NC-SA 4.0" },
        { "https://cyberjapandata.gsi.go.jp/xyz/seamlessphoto/{z}/{x}/{y}.jpg", folder / L"japan", 18, kFirst, Japan(),
          "Japan: GSI Tiles (Geospatial Information Authority of Japan) https://maps.gsi.go.jp/development/ichiran.html, light and colors changed", kDays, true },
        { "https://wmts.geo.admin.ch/1.0.0/ch.swisstopo.swissimage/default/current/3857/{z}/{x}/{y}.jpeg", folder / L"switzerland", 19, kFirst, Switzerland(),
          "Switzerland: \xc2\xa9 swisstopo (SWISSIMAGE)", kDays },
        { "https://basemap.nationalmap.gov/arcgis/rest/services/USGSImageryOnly/MapServer/tile/{z}/{y}/{x}", folder / L"united-states", 16, kFirst, UnitedStates(),
          "United States: U.S. Geological Survey, The National Map; USDA", kDays } };
}
