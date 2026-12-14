// The library's artists' pictures: <card>/Music/Artists/<name>.jpg (or .png), the name as the
// artist's (cardName()'s file-safe form). Put there by hand, they're the ones shown; an artist
// without one has its picture asked of YouTube Music once (an artist search whose first artist
// result has exactly that name) and saved there, so it shows from the next time the list opens.
// One request at a time, in the background; with no Wi-Fi they wait for the next time.
#pragma once
#include <string>
#include <vector>

namespace rondo::shell {

// the folder the pictures are in
std::string artistPicturesDir();
// the artist's picture on the card, else "" (and one is asked of YouTube Music)
std::string artistPicture(const std::string& name);
// these artists' pictures fetched now where missing (Artists opening)
void artistPicturesWant(const std::vector<std::string>& names);

}  // namespace rondo::shell
