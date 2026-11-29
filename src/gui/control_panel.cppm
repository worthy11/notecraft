module;

#include <SFML/Graphics.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

module notecraft.gui:control_panel;

import notecraft.instruments;
import notecraft.playback;

namespace notecraft::gui {

enum class ControlAction {
  None,
  Play,
  Pause,
  Stop,
  BpmDown,
  BpmUp,
  Instrument0,
  Instrument1,
  Instrument2,
  ToggleMixer,
  ToggleMenu,
  MenuClose,
  ToggleHelp,
  HelpClose,
  SaveProject,
  OpenProject,
  ExportMidi,
  ImportMidi,
};

class ControlPanel {
public:
  static constexpr float toolbar_h = 56.f;
  static constexpr float splitter_w = 6.f;
  static constexpr float min_mixer_w = 180.f;
  static constexpr float min_piano_w = 360.f;
  static constexpr float scrollbar_h = 12.f;

  void set_window_size(sf::Vector2f size) {
    window_size_ = size;
    clamp_mixer_width();
    rebuild();
  }

  void set_font(const sf::Font* font) { font_ = font; }

  void set_status(playback::State state,
                  double bpm,
                  const std::array<instruments::Instrument, 3>& instruments,
                  int instrument_index,
                  bool mixer_open,
                  bool menu_open,
                  bool help_open) {
    const bool layout_changed =
        mixer_open_ != mixer_open || menu_open_ != menu_open ||
        help_open_ != help_open || instrument_index_ != instrument_index ||
        window_size_.x <= 0.f;

    state_ = state;
    bpm_ = bpm;
    instruments_ = instruments;
    instrument_index_ = std::clamp(instrument_index, 0, 2);
    mixer_open_ = mixer_open;
    menu_open_ = menu_open;
    help_open_ = help_open;

    if (layout_changed || buttons_.empty()) {
      rebuild();
      return;
    }

    sync_slider_values();
    rebuild_toolbar_only();
  }

  bool mixer_open() const { return mixer_open_; }

  sf::FloatRect toolbar_bounds() const {
    return {{0.f, 0.f}, {window_size_.x, toolbar_h}};
  }

  sf::FloatRect splitter_bounds() const {
    if (!mixer_open_) {
      return {};
    }
    return {{window_size_.x - mixer_w_ - splitter_w, toolbar_h},
            {splitter_w, std::max(0.f, window_size_.y - toolbar_h)}};
  }

  sf::FloatRect mixer_bounds() const {
    if (!mixer_open_) {
      return {};
    }
    return {{window_size_.x - mixer_w_, toolbar_h},
            {mixer_w_, std::max(0.f, window_size_.y - toolbar_h)}};
  }

  sf::FloatRect piano_bounds() const {
    const float right = mixer_open_ ? mixer_w_ + splitter_w : 0.f;
    return {{0.f, toolbar_h},
            {std::max(0.f, window_size_.x - right),
             std::max(0.f, window_size_.y - toolbar_h)}};
  }

  bool over_splitter(sf::Vector2f pos) const {
    return splitter_bounds().contains(pos) || dragging_splitter_;
  }

  bool hits_side_panel(sf::Vector2f pos) const {
    return splitter_bounds().contains(pos) || mixer_bounds().contains(pos);
  }

  bool take_layout_changed() {
    const bool changed = layout_changed_;
    layout_changed_ = false;
    return changed;
  }

  ControlAction handle_mouse_press(sf::Vector2f pos) {
    for (const auto& button : buttons_) {
      if (button.rect.contains(pos)) {
        return button.action;
      }
    }

    if (mixer_open_ && splitter_bounds().contains(pos)) {
      dragging_splitter_ = true;
      set_mixer_width_from_x(pos.x);
      return ControlAction::None;
    }

    if (mixer_open_ && mixer_bounds().contains(pos)) {
      if (scrollbar_track().contains(pos) && max_mixer_scroll() > 0.f) {
        dragging_scroll_ = true;
        set_scroll_from_x(pos.x);
        return ControlAction::None;
      }
      for (auto& slider : sliders_) {
        if (hit_rect(slider).contains(pos)) {
          dragging_ = slider.id;
          set_slider_from_y(slider, pos.y);
          return ControlAction::None;
        }
      }
    }
    return ControlAction::None;
  }

  bool handle_mouse_drag(sf::Vector2f pos) {
    if (dragging_splitter_) {
      set_mixer_width_from_x(pos.x);
      return true;
    }
    if (dragging_scroll_) {
      set_scroll_from_x(pos.x);
      return true;
    }
    if (!dragging_) {
      return false;
    }
    if (auto* slider = find_slider(*dragging_)) {
      set_slider_from_y(*slider, pos.y);
      return true;
    }
    dragging_.reset();
    return false;
  }

  void handle_mouse_release() {
    dragging_.reset();
    dragging_scroll_ = false;
    dragging_splitter_ = false;
  }

  void handle_scroll(float delta) {
    if (!mixer_open_ || max_mixer_scroll() <= 0.f) {
      return;
    }
    mixer_scroll_x_ =
        std::clamp(mixer_scroll_x_ - delta * 40.f, 0.f, max_mixer_scroll());
  }

  bool take_instrument_edit(instruments::Instrument& out) {
    if (!instrument_dirty_) {
      return false;
    }
    out = instruments_[static_cast<std::size_t>(instrument_index_)];
    instrument_dirty_ = false;
    return true;
  }

  void draw(sf::RenderTarget& target) const {
    sf::RectangleShape toolbar(toolbar_bounds().size);
    toolbar.setPosition(toolbar_bounds().position);
    toolbar.setFillColor(sf::Color(22, 22, 28));
    target.draw(toolbar);

    for (const auto& button : buttons_) {
      if (button.in_menu && !menu_open_) {
        continue;
      }
      if (button.in_help) {
        continue;
      }
      draw_button(target, button);
    }

    if (mixer_open_) {
      draw_splitter(target);
      draw_mixer(target);
    }

    if (help_open_) {
      draw_help(target);
      for (const auto& button : buttons_) {
        if (button.in_help) {
          draw_button(target, button);
        }
      }
    }
  }

private:
  enum class SliderId { Attack, Decay, Sustain, Release, Gain };

  struct Button {
    sf::FloatRect rect;
    ControlAction action = ControlAction::None;
    std::string label;
    bool active = false;
    bool in_menu = false;
    bool in_help = false;
  };

  struct Slider {
    SliderId id = SliderId::Attack;
    float content_x = 0.f;
    float value = 0.f;
    float min = 0.f;
    float max = 1.f;
    const char* label = "";
  };

  sf::FloatRect slider_track(const Slider& slider) const {
    const auto panel = mixer_bounds();
    return {{panel.position.x + slider.content_x - mixer_scroll_x_, slider_top_},
            {track_w_, track_h_}};
  }

  sf::FloatRect hit_rect(const Slider& slider) const {
    constexpr float pad = 10.f;
    const auto track = slider_track(slider);
    return {{track.position.x - pad, track.position.y - 4.f},
            {track.size.x + 2.f * pad, track.size.y + 8.f}};
  }

  float max_mixer_scroll() const {
    return std::max(0.f, mixer_content_w_ - mixer_w_);
  }

  void clamp_mixer_width() {
    const float max_w =
        std::max(min_mixer_w, window_size_.x - min_piano_w - splitter_w);
    mixer_w_ = std::clamp(mixer_w_, min_mixer_w, max_w);
  }

  void set_mixer_width_from_x(float x) {
    const float previous = mixer_w_;
    mixer_w_ = window_size_.x - x - splitter_w * 0.5f;
    clamp_mixer_width();
    if (std::abs(mixer_w_ - previous) > 0.5f) {
      layout_changed_ = true;
      rebuild();
    }
  }

  sf::FloatRect scrollbar_track() const {
    const auto panel = mixer_bounds();
    return {{panel.position.x + 8.f, panel.position.y + panel.size.y - scrollbar_h - 4.f},
            {std::max(0.f, panel.size.x - 16.f), scrollbar_h}};
  }

  sf::FloatRect scrollbar_thumb() const {
    const auto track = scrollbar_track();
    const float max_scroll = max_mixer_scroll();
    if (max_scroll <= 0.f || track.size.x <= 0.f) {
      return {};
    }
    const float ratio = mixer_w_ / std::max(mixer_content_w_, 1.f);
    const float thumb_w = std::clamp(track.size.x * ratio, 24.f, track.size.x);
    const float travel = track.size.x - thumb_w;
    const float x = track.position.x + (mixer_scroll_x_ / max_scroll) * travel;
    return {{x, track.position.y}, {thumb_w, track.size.y}};
  }

  void set_scroll_from_x(float x) {
    const auto track = scrollbar_track();
    const auto thumb = scrollbar_thumb();
    const float travel = std::max(0.f, track.size.x - thumb.size.x);
    if (travel <= 0.f) {
      mixer_scroll_x_ = 0.f;
      return;
    }
    const float t =
        std::clamp((x - track.position.x - thumb.size.x * 0.5f) / travel, 0.f, 1.f);
    mixer_scroll_x_ = t * max_mixer_scroll();
  }

  sf::FloatRect mixer_clip_bounds() const {
    const auto panel = mixer_bounds();
    return {{panel.position.x, panel.position.y},
            {panel.size.x, std::max(0.f, panel.size.y - scrollbar_h - 8.f)}};
  }

  Slider* find_slider(SliderId id) {
    for (auto& slider : sliders_) {
      if (slider.id == id) {
        return &slider;
      }
    }
    return nullptr;
  }

  void add_button(float& x,
                  float y,
                  float w,
                  float h,
                  ControlAction action,
                  std::string label,
                  bool active = false,
                  bool in_menu = false,
                  bool in_help = false) {
    buttons_.push_back(Button{{{x, y}, {w, h}},
                              action,
                              std::move(label),
                              active,
                              in_menu,
                              in_help});
    if (!in_menu && !in_help) {
      x += w + 6.f;
    }
  }

  void rebuild_toolbar_only() {
    buttons_.clear();
    float x = 10.f;
    const float y = 12.f;
    const float h = 32.f;
    float menu_x = 10.f;

    add_button(x, y, 72.f, h, ControlAction::ToggleMenu, "Menu", menu_open_);
    x += 10.f;

    add_button(x, y, 64.f, h, ControlAction::Play, "Play",
               state_ == playback::State::Playing);
    add_button(x, y, 72.f, h, ControlAction::Pause, "Pause",
               state_ == playback::State::Paused);
    add_button(x, y, 64.f, h, ControlAction::Stop, "Stop",
               state_ == playback::State::Stopped);
    x += 8.f;

    add_button(x, y, 28.f, h, ControlAction::BpmDown, "");
    char bpm_label[32];
    std::snprintf(bpm_label, sizeof(bpm_label), "BPM %d",
                  static_cast<int>(std::lround(bpm_)));
    add_button(x, y, 86.f, h, ControlAction::None, bpm_label);
    add_button(x, y, 28.f, h, ControlAction::BpmUp, "");
    x += 8.f;

    constexpr std::array names{"Piano", "Bass", "Synth"};
    for (int i = 0; i < 3; ++i) {
      add_button(x, y, 70.f, h,
                 static_cast<ControlAction>(
                     static_cast<int>(ControlAction::Instrument0) + i),
                 names[static_cast<std::size_t>(i)], instrument_index_ == i);
    }
    x += 8.f;

    add_button(x, y, 78.f, h, ControlAction::ToggleMixer, "Mixer", mixer_open_);

    if (menu_open_) {
      float menu_y = toolbar_h;
      const float item_h = 30.f;
      const float item_w = 168.f;
      add_button(menu_x, menu_y, item_w, item_h, ControlAction::SaveProject,
                 "Save Project", false, true);
      menu_y += item_h + 2.f;
      add_button(menu_x, menu_y, item_w, item_h, ControlAction::OpenProject,
                 "Open Project", false, true);
      menu_y += item_h + 2.f;
      add_button(menu_x, menu_y, item_w, item_h, ControlAction::ExportMidi,
                 "Export MIDI", false, true);
      menu_y += item_h + 2.f;
      add_button(menu_x, menu_y, item_w, item_h, ControlAction::ImportMidi,
                 "Import MIDI", false, true);
      menu_y += item_h + 2.f;
      add_button(menu_x, menu_y, item_w, item_h, ControlAction::ToggleMixer,
                 mixer_open_ ? "Hide Mixer" : "Show Mixer", false, true);
      menu_y += item_h + 2.f;
      add_button(menu_x, menu_y, item_w, item_h, ControlAction::ToggleHelp, "Help",
                 false, true);
      menu_y += item_h + 2.f;
      add_button(menu_x, menu_y, item_w, item_h, ControlAction::MenuClose, "Close",
                 false, true);
    }

    if (help_open_) {
      const float panel_w = 520.f;
      const float panel_h = 420.f;
      const float panel_x = (window_size_.x - panel_w) * 0.5f;
      const float panel_y = (window_size_.y - panel_h) * 0.5f;
      float close_x = panel_x + panel_w - 96.f;
      add_button(close_x, panel_y + 12.f, 80.f, 28.f, ControlAction::HelpClose,
                 "Close", false, false, true);
    }
  }

  void sync_slider_values() {
    if (sliders_.empty()) {
      return;
    }
    const auto& instrument =
        instruments_[static_cast<std::size_t>(instrument_index_)];
    for (auto& slider : sliders_) {
      if (dragging_ && *dragging_ == slider.id) {
        continue;
      }
      switch (slider.id) {
        case SliderId::Attack:
          slider.value = static_cast<float>(instrument.adsr.attack);
          break;
        case SliderId::Decay:
          slider.value = static_cast<float>(instrument.adsr.decay);
          break;
        case SliderId::Sustain:
          slider.value = static_cast<float>(instrument.adsr.sustain);
          break;
        case SliderId::Release:
          slider.value = static_cast<float>(instrument.adsr.release);
          break;
        case SliderId::Gain:
          slider.value = instrument.gain;
          break;
      }
    }
  }

  void rebuild() {
    const auto keep_drag = dragging_;
    sliders_.clear();
    rebuild_toolbar_only();

    if (!mixer_open_) {
      dragging_.reset();
      dragging_scroll_ = false;
      return;
    }

    const auto& instrument =
        instruments_[static_cast<std::size_t>(instrument_index_)];
    const auto panel = mixer_bounds();
    constexpr float gap = 48.f;
    constexpr float pad_left = 20.f;
    track_w_ = 18.f;
    slider_top_ = panel.position.y + 120.f;
    track_h_ = std::max(80.f, panel.size.y - 180.f - scrollbar_h);
    mixer_content_w_ = pad_left + 4.f * gap + track_w_ + 28.f;
    mixer_scroll_x_ = std::clamp(mixer_scroll_x_, 0.f, max_mixer_scroll());

    auto add_slider = [&](SliderId id, const char* label, float value, float min,
                          float max, int column) {
      Slider slider;
      slider.id = id;
      slider.label = label;
      slider.value = value;
      slider.min = min;
      slider.max = max;
      slider.content_x = pad_left + static_cast<float>(column) * gap;
      sliders_.push_back(slider);
    };

    add_slider(SliderId::Attack, "A", static_cast<float>(instrument.adsr.attack),
               0.f, 2.f, 0);
    add_slider(SliderId::Decay, "D", static_cast<float>(instrument.adsr.decay),
               0.f, 2.f, 1);
    add_slider(SliderId::Sustain, "S",
               static_cast<float>(instrument.adsr.sustain), 0.f, 1.f, 2);
    add_slider(SliderId::Release, "R",
               static_cast<float>(instrument.adsr.release), 0.f, 3.f, 3);
    add_slider(SliderId::Gain, "Vol", instrument.gain, 0.f, 1.f, 4);

    dragging_ = keep_drag;
    if (dragging_ && find_slider(*dragging_) == nullptr) {
      dragging_.reset();
    }
  }

  void set_slider_from_y(Slider& slider, float y) {
    const auto track = slider_track(slider);
    const float t = std::clamp(
        (track.position.y + track.size.y - y) / track.size.y, 0.f, 1.f);
    slider.value = slider.min + t * (slider.max - slider.min);

    auto& instrument = instruments_[static_cast<std::size_t>(instrument_index_)];
    switch (slider.id) {
      case SliderId::Attack:
        instrument.adsr.attack = slider.value;
        break;
      case SliderId::Decay:
        instrument.adsr.decay = slider.value;
        break;
      case SliderId::Sustain:
        instrument.adsr.sustain = slider.value;
        break;
      case SliderId::Release:
        instrument.adsr.release = slider.value;
        break;
      case SliderId::Gain:
        instrument.gain = slider.value;
        break;
    }
    instrument_dirty_ = true;
  }

  void draw_icon(sf::RenderTarget& target,
                 ControlAction action,
                 sf::Vector2f center,
                 sf::Color color) const {
    constexpr float s = 5.f;
    switch (action) {
      case ControlAction::ToggleMenu: {
        for (int i = -1; i <= 1; ++i) {
          sf::RectangleShape line{{12.f, 2.f}};
          line.setOrigin({6.f, 1.f});
          line.setPosition({center.x, center.y + static_cast<float>(i) * 4.f});
          line.setFillColor(color);
          target.draw(line);
        }
        break;
      }
      case ControlAction::Play: {
        sf::ConvexShape tri(3);
        tri.setPoint(0, {center.x - 4.f, center.y - 6.f});
        tri.setPoint(1, {center.x - 4.f, center.y + 6.f});
        tri.setPoint(2, {center.x + 6.f, center.y});
        tri.setFillColor(color);
        target.draw(tri);
        break;
      }
      case ControlAction::Pause: {
        sf::RectangleShape a{{3.f, 12.f}};
        a.setPosition({center.x - 5.f, center.y - 6.f});
        a.setFillColor(color);
        target.draw(a);
        sf::RectangleShape b{{3.f, 12.f}};
        b.setPosition({center.x + 2.f, center.y - 6.f});
        b.setFillColor(color);
        target.draw(b);
        break;
      }
      case ControlAction::Stop: {
        sf::RectangleShape sq{{10.f, 10.f}};
        sq.setPosition({center.x - 5.f, center.y - 5.f});
        sq.setFillColor(color);
        target.draw(sq);
        break;
      }
      case ControlAction::BpmDown: {
        sf::ConvexShape chev(3);
        chev.setPoint(0, {center.x + 3.f, center.y - 5.f});
        chev.setPoint(1, {center.x - 4.f, center.y});
        chev.setPoint(2, {center.x + 3.f, center.y + 5.f});
        chev.setFillColor(color);
        target.draw(chev);
        break;
      }
      case ControlAction::BpmUp: {
        sf::ConvexShape chev(3);
        chev.setPoint(0, {center.x - 3.f, center.y - 5.f});
        chev.setPoint(1, {center.x + 4.f, center.y});
        chev.setPoint(2, {center.x - 3.f, center.y + 5.f});
        chev.setFillColor(color);
        target.draw(chev);
        break;
      }
      case ControlAction::Instrument0: {
        sf::RectangleShape body{{10.f, 8.f}};
        body.setPosition({center.x - 5.f, center.y - 2.f});
        body.setFillColor(color);
        target.draw(body);
        for (int i = 0; i < 3; ++i) {
          sf::RectangleShape key{{2.f, 4.f}};
          key.setPosition({center.x - 4.f + static_cast<float>(i) * 3.5f,
                           center.y - 5.f});
          key.setFillColor(color);
          target.draw(key);
        }
        break;
      }
      case ControlAction::Instrument1: {
        sf::CircleShape body(5.f);
        body.setPosition({center.x - 5.f, center.y - 3.f});
        body.setFillColor(color);
        target.draw(body);
        sf::RectangleShape neck{{3.f, 10.f}};
        neck.setPosition({center.x - 1.5f, center.y - 8.f});
        neck.setFillColor(color);
        target.draw(neck);
        break;
      }
      case ControlAction::Instrument2: {
        sf::VertexArray wave(sf::PrimitiveType::LineStrip, 5);
        for (int i = 0; i < 5; ++i) {
          const float px = center.x - 8.f + static_cast<float>(i) * 4.f;
          const float py = center.y + ((i % 2 == 0) ? -5.f : 5.f);
          wave[static_cast<std::size_t>(i)].position = {px, py};
          wave[static_cast<std::size_t>(i)].color = color;
        }
        target.draw(wave);
        break;
      }
      case ControlAction::ToggleMixer: {
        for (int i = 0; i < 3; ++i) {
          const float px = center.x - 6.f + static_cast<float>(i) * 6.f;
          sf::RectangleShape track{{2.f, 12.f}};
          track.setPosition({px, center.y - 6.f});
          track.setFillColor(color);
          target.draw(track);
          sf::RectangleShape knob{{6.f, 3.f}};
          knob.setPosition({px - 2.f, center.y - 4.f + static_cast<float>(i) * 3.f});
          knob.setFillColor(color);
          target.draw(knob);
        }
        break;
      }
      case ControlAction::SaveProject: {
        sf::RectangleShape disk{{11.f, 11.f}};
        disk.setPosition({center.x - 5.5f, center.y - 5.5f});
        disk.setFillColor(color);
        target.draw(disk);
        sf::RectangleShape label{{7.f, 4.f}};
        label.setPosition({center.x - 3.5f, center.y - 5.f});
        label.setFillColor(sf::Color(45, 45, 55));
        target.draw(label);
        break;
      }
      case ControlAction::OpenProject: {
        sf::RectangleShape folder{{12.f, 9.f}};
        folder.setPosition({center.x - 6.f, center.y - 3.f});
        folder.setFillColor(color);
        target.draw(folder);
        sf::RectangleShape tab{{6.f, 3.f}};
        tab.setPosition({center.x - 6.f, center.y - 5.f});
        tab.setFillColor(color);
        target.draw(tab);
        break;
      }
      case ControlAction::ExportMidi: {
        sf::RectangleShape shaft{{2.f, 8.f}};
        shaft.setPosition({center.x - 1.f, center.y - 6.f});
        shaft.setFillColor(color);
        target.draw(shaft);
        sf::ConvexShape tip(3);
        tip.setPoint(0, {center.x - 5.f, center.y + 1.f});
        tip.setPoint(1, {center.x + 5.f, center.y + 1.f});
        tip.setPoint(2, {center.x, center.y + 7.f});
        tip.setFillColor(color);
        target.draw(tip);
        break;
      }
      case ControlAction::ImportMidi: {
        sf::RectangleShape shaft{{2.f, 8.f}};
        shaft.setPosition({center.x - 1.f, center.y - 2.f});
        shaft.setFillColor(color);
        target.draw(shaft);
        sf::ConvexShape tip(3);
        tip.setPoint(0, {center.x - 5.f, center.y - 1.f});
        tip.setPoint(1, {center.x + 5.f, center.y - 1.f});
        tip.setPoint(2, {center.x, center.y - 7.f});
        tip.setFillColor(color);
        target.draw(tip);
        break;
      }
      case ControlAction::ToggleHelp: {
        if (font_ != nullptr) {
          sf::Text mark(*font_, "?", 16);
          mark.setFillColor(color);
          mark.setStyle(sf::Text::Bold);
          const auto b = mark.getLocalBounds();
          mark.setOrigin({b.position.x + b.size.x * 0.5f,
                          b.position.y + b.size.y * 0.5f});
          mark.setPosition(center);
          target.draw(mark);
        }
        break;
      }
      case ControlAction::MenuClose:
      case ControlAction::HelpClose: {
        sf::RectangleShape a{{12.f, 2.f}};
        a.setOrigin({6.f, 1.f});
        a.setPosition(center);
        a.setRotation(sf::degrees(45.f));
        a.setFillColor(color);
        target.draw(a);
        sf::RectangleShape b{{12.f, 2.f}};
        b.setOrigin({6.f, 1.f});
        b.setPosition(center);
        b.setRotation(sf::degrees(-45.f));
        b.setFillColor(color);
        target.draw(b);
        break;
      }
      case ControlAction::None:
      default: {
        sf::CircleShape dot(s * 0.35f);
        dot.setOrigin({s * 0.35f, s * 0.35f});
        dot.setPosition(center);
        dot.setFillColor(color);
        target.draw(dot);
        break;
      }
    }
  }

  void draw_button(sf::RenderTarget& target, const Button& button) const {
    sf::RectangleShape shape(button.rect.size);
    shape.setPosition(button.rect.position);
    shape.setFillColor(button.active ? sf::Color(70, 120, 180)
                                     : sf::Color(45, 45, 55));
    shape.setOutlineThickness(1.f);
    shape.setOutlineColor(sf::Color(90, 90, 110));
    target.draw(shape);

    const bool has_icon = button.action != ControlAction::None;
    const float icon_slot = has_icon ? 22.f : 0.f;
    const sf::Color icon_color(230, 230, 235);
    if (has_icon) {
      draw_icon(target, button.action,
                {button.rect.position.x + 12.f,
                 button.rect.position.y + button.rect.size.y * 0.5f},
                icon_color);
    }

    if (font_ == nullptr || button.label.empty()) {
      return;
    }
    sf::Text text(*font_, button.label, 13);
    text.setFillColor(sf::Color(230, 230, 235));
    const auto bounds = text.getLocalBounds();
    const float text_left = button.rect.position.x + icon_slot + 4.f;
    const float available = button.rect.size.x - icon_slot - 8.f;
    text.setPosition(
        {text_left + std::max(0.f, (available - bounds.size.x) * 0.5f) -
             bounds.position.x,
         button.rect.position.y + (button.rect.size.y - bounds.size.y) * 0.5f -
             bounds.position.y});
    target.draw(text);
  }

  void draw_splitter(sf::RenderTarget& target) const {
    const auto split = splitter_bounds();
    sf::RectangleShape bar(split.size);
    bar.setPosition(split.position);
    bar.setFillColor(dragging_splitter_ ? sf::Color(120, 120, 150)
                                        : sf::Color(50, 50, 62));
    target.draw(bar);

    const float mid_x = split.position.x + split.size.x * 0.5f;
    const float mid_y = split.position.y + split.size.y * 0.5f;
    for (int i = -1; i <= 1; ++i) {
      sf::CircleShape grip(1.6f);
      grip.setOrigin({1.6f, 1.6f});
      grip.setPosition({mid_x, mid_y + static_cast<float>(i) * 8.f});
      grip.setFillColor(sf::Color(170, 170, 190));
      target.draw(grip);
    }
  }

  void draw_mixer(sf::RenderTarget& target) const {
    const auto panel = mixer_bounds();
    sf::RectangleShape background(panel.size);
    background.setPosition(panel.position);
    background.setFillColor(sf::Color(18, 18, 24));
    background.setOutlineThickness(1.f);
    background.setOutlineColor(sf::Color(60, 60, 80));
    target.draw(background);

    if (font_ != nullptr) {
      const auto& instrument =
          instruments_[static_cast<std::size_t>(instrument_index_)];
      sf::Text title(*font_, std::string(instrument.name) + " Mixer", 18);
      title.setFillColor(sf::Color(240, 240, 245));
      title.setPosition({panel.position.x + 16.f, panel.position.y + 16.f});
      target.draw(title);

      sf::Text hint(*font_, "ADSR / Volume", 13);
      hint.setFillColor(sf::Color(160, 160, 175));
      hint.setPosition({panel.position.x + 16.f, panel.position.y + 44.f});
      target.draw(hint);
    }

    draw_envelope_preview(target, panel);

    const auto clip = mixer_clip_bounds();
    const auto previous_view = target.getView();
    const auto target_size = sf::Vector2f(target.getSize());
    if (target_size.x > 0.f && target_size.y > 0.f && clip.size.x > 0.f &&
        clip.size.y > 0.f) {
      sf::View view(clip);
      view.setViewport(
          {{clip.position.x / target_size.x, clip.position.y / target_size.y},
           {clip.size.x / target_size.x, clip.size.y / target_size.y}});
      target.setView(view);
    }

    for (const auto& slider : sliders_) {
      const auto track_rect = slider_track(slider);
      sf::RectangleShape track(track_rect.size);
      track.setPosition(track_rect.position);
      track.setFillColor(sf::Color(35, 35, 45));
      track.setOutlineThickness(1.f);
      track.setOutlineColor(sf::Color(70, 70, 90));
      target.draw(track);

      const float t =
          (slider.value - slider.min) / std::max(0.0001f, slider.max - slider.min);
      const float fill_h = track_rect.size.y * t;
      sf::RectangleShape fill{{track_rect.size.x, fill_h}};
      fill.setPosition({track_rect.position.x,
                        track_rect.position.y + track_rect.size.y - fill_h});
      fill.setFillColor(sf::Color(255, 140, 60));
      target.draw(fill);

      sf::CircleShape knob(7.f);
      knob.setOrigin({7.f, 7.f});
      knob.setPosition({track_rect.position.x + track_rect.size.x * 0.5f,
                        track_rect.position.y + track_rect.size.y - fill_h});
      knob.setFillColor(sf::Color(255, 200, 140));
      knob.setOutlineThickness(1.f);
      knob.setOutlineColor(sf::Color(255, 160, 80));
      target.draw(knob);

      if (font_ != nullptr) {
        sf::Text label(*font_, slider.label, 14);
        label.setFillColor(sf::Color(220, 220, 230));
        label.setPosition({track_rect.position.x + 3.f,
                           track_rect.position.y + track_rect.size.y + 8.f});
        target.draw(label);

        char value[16];
        std::snprintf(value, sizeof(value), "%.2f", slider.value);
        sf::Text value_text(*font_, value, 11);
        value_text.setFillColor(sf::Color(180, 180, 190));
        value_text.setPosition(
            {track_rect.position.x - 2.f, track_rect.position.y - 18.f});
        target.draw(value_text);
      }
    }

    target.setView(previous_view);

    if (max_mixer_scroll() > 0.f) {
      const auto track = scrollbar_track();
      sf::RectangleShape bar(track.size);
      bar.setPosition(track.position);
      bar.setFillColor(sf::Color(30, 30, 38));
      target.draw(bar);

      const auto thumb = scrollbar_thumb();
      sf::RectangleShape knob(thumb.size);
      knob.setPosition(thumb.position);
      knob.setFillColor(sf::Color(90, 90, 110));
      target.draw(knob);
    }
  }

  void draw_help(sf::RenderTarget& target) const {
    sf::RectangleShape dim(window_size_);
    dim.setFillColor(sf::Color(0, 0, 0, 150));
    target.draw(dim);

    const float panel_w = 520.f;
    const float panel_h = 420.f;
    const float panel_x = (window_size_.x - panel_w) * 0.5f;
    const float panel_y = (window_size_.y - panel_h) * 0.5f;
    sf::RectangleShape panel{{panel_w, panel_h}};
    panel.setPosition({panel_x, panel_y});
    panel.setFillColor(sf::Color(24, 24, 32));
    panel.setOutlineThickness(1.f);
    panel.setOutlineColor(sf::Color(90, 90, 120));
    target.draw(panel);

    if (font_ == nullptr) {
      return;
    }

    sf::Text title(*font_, "NoteCraft - Help", 20);
    title.setFillColor(sf::Color(245, 245, 250));
    title.setPosition({panel_x + 20.f, panel_y + 16.f});
    target.draw(title);

    static constexpr std::array lines{
        "Play / Pause / Stop - odtwarzanie utworu",
        "BPM +/- - zmiana tempa",
        "Piano / Bass / Synth - aktywna sciezka (wlasna melodia)",
        "Mixer - ADSR / Volume aktywnej sciezki",
        "LPM - dodaj / przesun nute; prawa krawedz - resize",
        "PPM (trzymaj) - usuwaj nuty aktywnej sciezki",
        "Klik klawisza / nuty - podglad dzwieku sciezki",
        "QWERTY (FL): Z=C5, Q=C6; -/= zmienia oktave",
        "Scroll - pion; Shift+scroll - czas; Ctrl+scroll - zoom",
        "Przeciagnij na pustym polu - zaznaczanie nut",
        "Ctrl+C/X/V - kopiuj / wytnij / wklej; Delete - usun",
        "Ctrl+A - zaznacz wszystkie nuty aktywnej sciezki",
        "Menu - Save/Open projektu, Export/Import MIDI, Help",
    };

    float y = panel_y + 56.f;
    for (const char* line : lines) {
      sf::Text text(*font_, line, 14);
      text.setFillColor(sf::Color(210, 210, 220));
      text.setPosition({panel_x + 20.f, y});
      target.draw(text);
      y += 26.f;
    }
  }

  void draw_envelope_preview(sf::RenderTarget& target,
                             sf::FloatRect panel) const {
    const auto& adsr =
        instruments_[static_cast<std::size_t>(instrument_index_)].adsr;
    const sf::FloatRect box{{panel.position.x + 16.f, panel.position.y + 68.f},
                            {panel.size.x - 32.f, 40.f}};
    sf::RectangleShape frame(box.size);
    frame.setPosition(box.position);
    frame.setFillColor(sf::Color(28, 28, 36));
    frame.setOutlineThickness(1.f);
    frame.setOutlineColor(sf::Color(70, 70, 90));
    target.draw(frame);

    const float total = static_cast<float>(
        std::max(0.05, adsr.attack + adsr.decay + 0.35 + adsr.release));
    auto x_at = [&](double seconds) {
      return box.position.x +
             box.size.x * static_cast<float>(seconds / total);
    };
    auto y_at = [&](double level) {
      return box.position.y + box.size.y * (1.f - static_cast<float>(level));
    };

    sf::VertexArray line(sf::PrimitiveType::LineStrip, 5);
    line[0].position = {x_at(0.0), y_at(0.0)};
    line[1].position = {x_at(adsr.attack), y_at(1.0)};
    line[2].position = {x_at(adsr.attack + adsr.decay), y_at(adsr.sustain)};
    line[3].position = {
        x_at(adsr.attack + adsr.decay + 0.35), y_at(adsr.sustain)};
    line[4].position = {
        x_at(adsr.attack + adsr.decay + 0.35 + adsr.release), y_at(0.0)};
    for (std::size_t i = 0; i < line.getVertexCount(); ++i) {
      line[i].color = sf::Color(255, 150, 70);
    }
    target.draw(line);
  }

  sf::Vector2f window_size_{1280.f, 720.f};
  const sf::Font* font_ = nullptr;
  playback::State state_ = playback::State::Stopped;
  double bpm_ = 120.0;
  std::array<instruments::Instrument, 3> instruments_{
      instruments::piano(), instruments::bass(), instruments::synth()};
  int instrument_index_ = 0;
  bool mixer_open_ = true;
  bool menu_open_ = false;
  bool help_open_ = false;
  bool instrument_dirty_ = false;
  bool layout_changed_ = false;
  std::vector<Button> buttons_;
  std::vector<Slider> sliders_;
  std::optional<SliderId> dragging_;
  bool dragging_scroll_ = false;
  bool dragging_splitter_ = false;
  float mixer_w_ = 240.f;
  float mixer_scroll_x_ = 0.f;
  float mixer_content_w_ = 240.f;
  float slider_top_ = 0.f;
  float track_h_ = 80.f;
  float track_w_ = 18.f;
};

}  // namespace notecraft::gui
