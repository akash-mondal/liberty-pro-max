// What first person's settings menu and messages show (first_person.cpp),
// drawn on top of the frame by first_person_overlay.mm.
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace recomp::gen {

struct FirstPersonOverlay {
  bool menu = false;  // the settings menu is open
  std::string title;
  std::vector<std::pair<std::string, std::string>> rows;  // label, value ("" for none)
  int selected = -1;
  std::vector<std::string> footer;
  std::string message;  // a short message, "" for none
};

// What is up now, from any thread. False when nothing is.
bool GtaivFirstPersonOverlay(FirstPersonOverlay* out);

}  // namespace recomp::gen
