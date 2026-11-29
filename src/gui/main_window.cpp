module;

#include <SFML/Graphics.hpp>
#include <algorithm>
#include <array>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>

#include "file_dialog.hpp"

module notecraft.gui;

import :control_panel;
import :piano_roll;
import notecraft.midi;
import notecraft.playback;
import notecraft.project;

namespace notecraft::gui {

namespace {

bool load_ui_font(sf::Font& font) {
  constexpr std::array paths{
      "C:/Windows/Fonts/segoeui.ttf",
      "C:/Windows/Fonts/arial.ttf",
      "C:/Windows/Fonts/calibri.ttf",
      "/System/Library/Fonts/Supplemental/Arial.ttf",
      "/System/Library/Fonts/Helvetica.ttc",
  };
  for (const char* path : paths) {
    if (std::filesystem::exists(path) && font.openFromFile(path)) {
      return true;
    }
  }
  return false;
}

void apply_window_icon(sf::RenderWindow& window) {
  constexpr std::array paths{"assets/icon.png", "icon.png"};
  sf::Image icon;
  for (const char* path : paths) {
    if (icon.loadFromFile(path)) {
      window.setIcon(icon.getSize(), icon.getPixelsPtr());
      return;
    }
  }
}

std::optional<int> fl_key_offset(sf::Keyboard::Key key) {
  using K = sf::Keyboard::Key;
  switch (key) {
    case K::Z: return 0;
    case K::S: return 1;
    case K::X: return 2;
    case K::D: return 3;
    case K::C: return 4;
    case K::V: return 5;
    case K::G: return 6;
    case K::B: return 7;
    case K::H: return 8;
    case K::N: return 9;
    case K::J: return 10;
    case K::M: return 11;
    case K::Q: return 12;
    case K::Num2: return 13;
    case K::W: return 14;
    case K::Num3: return 15;
    case K::E: return 16;
    case K::R: return 17;
    case K::Num5: return 18;
    case K::T: return 19;
    case K::Num6: return 20;
    case K::Y: return 21;
    case K::Num7: return 22;
    case K::U: return 23;
    case K::I: return 24;
    default: return std::nullopt;
  }
}

}  // namespace

struct MainWindow::Impl {
  sf::RenderWindow window;
  sf::Font font;
  bool has_font = false;
  music::Sequence sequence;
  PianoRoll piano_roll;
  ControlPanel control_panel;
  playback::Player player;
  std::array<instruments::Instrument, 3> instruments{
      instruments::piano(), instruments::bass(), instruments::synth()};
  int instrument_index = 0;
  bool mixer_open = true;
  bool menu_open = false;
  bool help_open = false;
  sf::Clock frame_clock;
  std::optional<sf::Cursor> arrow_cursor;
  std::optional<sf::Cursor> resize_cursor;
  PianoCursor current_cursor = PianoCursor::Arrow;
  std::string title = "NoteCraft";
  std::filesystem::path project_path = "notecraft_project.json";
  std::filesystem::path midi_path = "notecraft_export.mid";
  std::optional<int> mouse_preview_pitch;
  std::set<int> keyboard_pitches;
  int typing_base_c = 60;

  explicit Impl(music::Sequence seq)
      : sequence(std::move(seq)), piano_roll(sequence) {
    has_font = load_ui_font(font);
    if (has_font) {
      control_panel.set_font(&font);
      piano_roll.set_font(&font);
    }
    player.set_bpm(sequence.tempo().bpm());
    player.set_instruments(instruments);
    player.set_active_track(instrument_index);
    piano_roll.set_active_track(instrument_index);
    arrow_cursor = sf::Cursor::createFromSystem(sf::Cursor::Type::Arrow);
    resize_cursor =
        sf::Cursor::createFromSystem(sf::Cursor::Type::SizeHorizontal);
  }

  void select_track(int track) {
    instrument_index = std::clamp(track, music::min_track, music::max_track);
    piano_roll.set_active_track(instrument_index);
    player.set_active_track(instrument_index);
    player.set_instruments(instruments);
  }

  void refresh_pressed_keys() {
    std::set<int> pressed = keyboard_pitches;
    if (const auto pitch = piano_roll.mouse_preview_pitch()) {
      pressed.insert(*pitch);
    }
    piano_roll.set_pressed_pitches(std::move(pressed));
  }

  void sync_mouse_preview() {
    const auto wanted = piano_roll.mouse_preview_pitch();
    if (wanted != mouse_preview_pitch) {
      if (mouse_preview_pitch) {
        player.preview_note_off(*mouse_preview_pitch);
      }
      mouse_preview_pitch = wanted;
      if (mouse_preview_pitch) {
        player.preview_note_on(*mouse_preview_pitch);
      }
    }
    refresh_pressed_keys();
  }

  void keyboard_note_on(int pitch) {
    pitch = std::clamp(pitch, music::min_pitch, music::max_pitch);
    if (keyboard_pitches.insert(pitch).second) {
      player.preview_note_on(pitch);
      refresh_pressed_keys();
    }
  }

  void keyboard_note_off(int pitch) {
    pitch = std::clamp(pitch, music::min_pitch, music::max_pitch);
    if (keyboard_pitches.erase(pitch) > 0) {
      player.preview_note_off(pitch);
      refresh_pressed_keys();
    }
  }

  void handle_typing_key(sf::Keyboard::Key key, bool pressed) {
    if (key == sf::Keyboard::Key::Hyphen ||
        key == sf::Keyboard::Key::Subtract) {
      if (pressed) {
        typing_base_c = std::max(music::min_pitch, typing_base_c - 12);
      }
      return;
    }
    if (key == sf::Keyboard::Key::Equal || key == sf::Keyboard::Key::Add) {
      if (pressed) {
        typing_base_c = std::min(music::max_pitch - 24, typing_base_c + 12);
      }
      return;
    }

    const auto offset = fl_key_offset(key);
    if (!offset) {
      return;
    }
    const int pitch = typing_base_c + *offset;
    if (pressed) {
      keyboard_note_on(pitch);
    } else {
      keyboard_note_off(pitch);
    }
  }

  instruments::Instrument& current_instrument() {
    return instruments[static_cast<std::size_t>(instrument_index)];
  }

  void layout() {
    const auto size = window.getSize();
    control_panel.set_window_size(
        {static_cast<float>(size.x), static_cast<float>(size.y)});
    refresh_controls();
    piano_roll.set_bounds(control_panel.piano_bounds());
  }

  void refresh_controls() {
    control_panel.set_status(player.state(), sequence.tempo().bpm(), instruments,
                             instrument_index, mixer_open, menu_open, help_open);
  }

  void sync_instrument_from_panel() {
    instruments::Instrument edited;
    if (control_panel.take_instrument_edit(edited)) {
      instruments[static_cast<std::size_t>(instrument_index)] = edited;
      player.set_instruments(instruments);
    }
  }

  void show_status(std::string_view message) {
    window.setTitle(title + " - " + std::string(message));
  }

  void show_error(std::string_view message) {
    show_status("Error: " + std::string(message));
  }

  project::Project current_project() const {
    return {sequence, instruments, instrument_index};
  }

  void apply_project(project::Project loaded) {
    player.stop();
    piano_roll.set_playhead(std::nullopt);
    sequence = std::move(loaded.sequence);
    instruments = loaded.instruments;
    select_track(loaded.instrument_index);
    player.set_sequence(sequence);
    player.set_bpm(sequence.tempo().bpm());
    refresh_controls();
  }

  bool open_file(const std::filesystem::path& path) {
    const auto extension = path.extension();
    if (extension == ".mid" || extension == ".midi") {
      auto loaded = midi::load(path);
      if (!loaded) {
        show_error(midi::describe(loaded.error()));
        return false;
      }
      music::Sequence imported;
      imported.tempo().set_bpm(loaded->tempo().bpm());
      for (const auto& entry : loaded->entries()) {
        auto note = entry.note;
        note.track = instrument_index;
        imported.add(note);
      }
      music::Sequence merged;
      merged.tempo().set_bpm(sequence.tempo().bpm());
      for (const auto& entry : sequence.entries()) {
        if (entry.note.track != instrument_index) {
          merged.add(entry.note);
        }
      }
      for (const auto& entry : imported.entries()) {
        merged.add(entry.note);
      }
      sequence = std::move(merged);
      player.set_sequence(sequence);
      player.set_bpm(sequence.tempo().bpm());
      midi_path = path;
      show_status("Imported MIDI to track " +
                  std::to_string(instrument_index));
      refresh_controls();
      return true;
    } else {
      auto loaded = project::load(path);
      if (!loaded) {
        show_error(project::describe(loaded.error()));
        return false;
      }
      apply_project(std::move(*loaded));
      project_path = path;
    }
    show_status("Opened " + path.filename().string());
    return true;
  }

  void* native_owner() {
    return static_cast<void*>(window.getNativeHandle());
  }

  void save_project() {
    const auto path = pick_save_file(
        L"NoteCraft project (*.json)|*.json|All files (*.*)|*.*|",
        L"Save NoteCraft project", project_path, L"json", native_owner());
    if (!path) {
      return;
    }
    if (const auto saved = project::save(current_project(), *path); !saved) {
      show_error(project::describe(saved.error()));
      return;
    }
    project_path = *path;
    show_status("Saved " + project_path.filename().string());
  }

  void export_midi() {
    const auto path =
        pick_save_file(L"MIDI file (*.mid)|*.mid|All files (*.*)|*.*|",
                       L"Export MIDI", midi_path, L"mid", native_owner());
    if (!path) {
      return;
    }
    if (const auto saved = midi::save(sequence, *path); !saved) {
      show_error(midi::describe(saved.error()));
      return;
    }
    midi_path = *path;
    show_status("Exported " + midi_path.filename().string());
  }

  void open_project_dialog() {
    const auto path = pick_open_file(
        L"NoteCraft project (*.json)|*.json|All files (*.*)|*.*|",
        L"Open NoteCraft project", project_path, native_owner());
    if (!path) {
      return;
    }
    open_file(*path);
  }

  void import_midi_dialog() {
    const auto path = pick_open_file(
        L"MIDI file (*.mid;*.midi)|*.mid;*.midi|All files (*.*)|*.*|",
        L"Import MIDI", midi_path, native_owner());
    if (!path) {
      return;
    }
    open_file(*path);
  }

  void update_cursor(sf::Vector2f pos) {
    const auto wanted = control_panel.over_splitter(pos)
                            ? PianoCursor::SizeHorizontal
                            : piano_roll.cursor_at(pos);
    if (wanted == current_cursor) {
      return;
    }
    current_cursor = wanted;
    if (wanted == PianoCursor::SizeHorizontal && resize_cursor) {
      window.setMouseCursor(*resize_cursor);
    } else if (arrow_cursor) {
      window.setMouseCursor(*arrow_cursor);
    }
  }

  void apply(ControlAction action) {
    switch (action) {
      case ControlAction::Play:
        player.set_sequence(sequence);
        player.set_instruments(instruments);
        player.set_active_track(instrument_index);
        player.set_bpm(sequence.tempo().bpm());
        player.play();
        break;
      case ControlAction::Pause:
        player.pause();
        break;
      case ControlAction::Stop:
        player.stop();
        piano_roll.set_playhead(std::nullopt);
        break;
      case ControlAction::BpmDown:
        sequence.tempo().set_bpm(sequence.tempo().bpm() - 5.0);
        player.set_bpm(sequence.tempo().bpm());
        break;
      case ControlAction::BpmUp:
        sequence.tempo().set_bpm(sequence.tempo().bpm() + 5.0);
        player.set_bpm(sequence.tempo().bpm());
        break;
      case ControlAction::Instrument0:
      case ControlAction::Instrument1:
      case ControlAction::Instrument2:
        select_track(static_cast<int>(action) -
                     static_cast<int>(ControlAction::Instrument0));
        break;
      case ControlAction::ToggleMixer:
        mixer_open = !mixer_open;
        menu_open = false;
        layout();
        return;
      case ControlAction::ToggleMenu:
        menu_open = !menu_open;
        help_open = false;
        break;
      case ControlAction::MenuClose:
        menu_open = false;
        break;
      case ControlAction::ToggleHelp:
        help_open = !help_open;
        menu_open = false;
        break;
      case ControlAction::HelpClose:
        help_open = false;
        break;
      case ControlAction::SaveProject:
        menu_open = false;
        save_project();
        break;
      case ControlAction::OpenProject:
        menu_open = false;
        open_project_dialog();
        break;
      case ControlAction::ExportMidi:
        menu_open = false;
        export_midi();
        break;
      case ControlAction::ImportMidi:
        menu_open = false;
        import_midi_dialog();
        break;
      case ControlAction::None:
        break;
    }
    refresh_controls();
  }
};

MainWindow::MainWindow(music::Sequence sequence, std::string title,
                       unsigned width, unsigned height)
    : impl_(std::make_unique<Impl>(std::move(sequence))) {
  impl_->title = title;
  impl_->window.create(sf::VideoMode({width, height}), std::move(title));
  apply_window_icon(impl_->window);
  impl_->layout();
}

bool MainWindow::open(const std::filesystem::path& path) {
  return impl_->open_file(path);
}

MainWindow::~MainWindow() = default;

MainWindow::MainWindow(MainWindow&&) noexcept = default;
MainWindow& MainWindow::operator=(MainWindow&&) noexcept = default;

void MainWindow::run() {
  while (impl_->window.isOpen()) {
    while (const std::optional event = impl_->window.pollEvent()) {
      if (event->is<sf::Event::Closed>()) {
        impl_->window.close();
      } else if (event->is<sf::Event::Resized>()) {
        const auto size = event->getIf<sf::Event::Resized>()->size;
        impl_->window.setView(sf::View(sf::FloatRect(
            {0.f, 0.f},
            {static_cast<float>(size.x), static_cast<float>(size.y)})));
        impl_->layout();
      } else if (const auto* pressed =
                     event->getIf<sf::Event::MouseButtonPressed>()) {
        const auto pos = sf::Vector2f(pressed->position);
        if (impl_->help_open) {
          if (pressed->button == sf::Mouse::Button::Left) {
            const auto action = impl_->control_panel.handle_mouse_press(pos);
            impl_->apply(action == ControlAction::None ? ControlAction::HelpClose
                                                       : action);
          }
        } else if (pressed->button == sf::Mouse::Button::Left) {
          const auto action = impl_->control_panel.handle_mouse_press(pos);
          if (action != ControlAction::None ||
              impl_->control_panel.hits_side_panel(pos) ||
              impl_->control_panel.toolbar_bounds().contains(pos)) {
            impl_->apply(action);
            if (impl_->control_panel.take_layout_changed()) {
              impl_->layout();
            }
            impl_->sync_instrument_from_panel();
            impl_->refresh_controls();
          } else {
            impl_->piano_roll.handle_mouse_press(pos, pressed->button);
            impl_->sync_mouse_preview();
          }
        } else if (!impl_->control_panel.toolbar_bounds().contains(pos) &&
                   !impl_->control_panel.hits_side_panel(pos)) {
          impl_->piano_roll.handle_mouse_press(pos, pressed->button);
          impl_->sync_mouse_preview();
        }
        impl_->update_cursor(pos);
      } else if (const auto* released =
                     event->getIf<sf::Event::MouseButtonReleased>()) {
        impl_->control_panel.handle_mouse_release();
        impl_->piano_roll.handle_mouse_release(released->button);
        impl_->sync_mouse_preview();
        impl_->sync_instrument_from_panel();
        impl_->refresh_controls();
        impl_->update_cursor(sf::Vector2f(released->position));
      } else if (const auto* moved = event->getIf<sf::Event::MouseMoved>()) {
        const auto pos = sf::Vector2f(moved->position);
        if (impl_->control_panel.handle_mouse_drag(pos)) {
          if (impl_->control_panel.take_layout_changed()) {
            impl_->layout();
          }
          impl_->sync_instrument_from_panel();
          impl_->refresh_controls();
        } else {
          impl_->piano_roll.handle_mouse_move(pos);
          impl_->sync_mouse_preview();
        }
        impl_->update_cursor(pos);
      } else if (const auto* key =
                     event->getIf<sf::Event::KeyPressed>()) {
        if (!impl_->help_open) {
          const bool ctrl =
              sf::Keyboard::isKeyPressed(sf::Keyboard::Key::LControl) ||
              sf::Keyboard::isKeyPressed(sf::Keyboard::Key::RControl);
          if (!impl_->piano_roll.handle_edit_key(key->code, ctrl)) {
            impl_->handle_typing_key(key->code, true);
          }
        }
      } else if (const auto* key =
                     event->getIf<sf::Event::KeyReleased>()) {
        impl_->handle_typing_key(key->code, false);
      } else if (const auto* wheel =
                     event->getIf<sf::Event::MouseWheelScrolled>()) {
        const auto pos = sf::Vector2f(wheel->position);
        if (impl_->control_panel.mixer_open() &&
            impl_->control_panel.mixer_bounds().contains(pos)) {
          impl_->control_panel.handle_scroll(wheel->delta);
        } else if (impl_->control_panel.piano_bounds().contains(pos)) {
          const bool shift =
              sf::Keyboard::isKeyPressed(sf::Keyboard::Key::LShift) ||
              sf::Keyboard::isKeyPressed(sf::Keyboard::Key::RShift);
          const bool ctrl =
              sf::Keyboard::isKeyPressed(sf::Keyboard::Key::LControl) ||
              sf::Keyboard::isKeyPressed(sf::Keyboard::Key::RControl);
          impl_->piano_roll.handle_scroll(wheel->delta, shift, ctrl);
        }
      }
    }

    const float dt = impl_->frame_clock.restart().asSeconds();
    impl_->piano_roll.update(dt);

    if (impl_->player.state() == playback::State::Playing) {
      impl_->piano_roll.set_playhead(impl_->player.position());
    }
    impl_->refresh_controls();

    impl_->window.clear(sf::Color(30, 30, 35));
    impl_->piano_roll.draw(impl_->window);
    impl_->control_panel.draw(impl_->window);
    impl_->window.display();
  }
}

}  // namespace notecraft::gui
