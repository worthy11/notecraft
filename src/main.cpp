#include <compare>

import notecraft.gui;

int main(int argc, char** argv) {
  notecraft::gui::MainWindow window(notecraft::music::Sequence{});
  if (argc > 1) {
    window.open(argv[1]);
  }
  window.run();
  return 0;
}
