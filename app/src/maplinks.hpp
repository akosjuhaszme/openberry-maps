#ifndef MAPLINKS_HPP_
#define MAPLINKS_HPP_

#include <string>

// Coordinates inside map links (C++03, no Qt, no exceptions).
namespace MapLinks
{
// The marked place of an OpenStreetMap link (?mlat=..&mlon=.., the links this app shares)
// or, without a marker, its map centre (#map=17/47.49/19.04).
bool openStreetMap(const std::string &link, double *lat, double *lon);

// The place itself in a long Google Maps link (!3d47.49!4d19.04). The "@47.49,19.04" part
// is only the middle of the sender's screen and can be streets away.
bool googlePlace(const std::string &link, double *lat, double *lon);
}

#endif /* MAPLINKS_HPP_ */
