module;

#include <SFML/Graphics.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

module notecraft.gui:piano_roll;

import notecraft.music;

namespace notecraft::gui {

enum class PianoCursor { Arrow, SizeHorizontal };

class PianoRoll {
public:
  explicit PianoRoll(music::Sequence& sequence) : sequence_(&sequence) {}

  void set_bounds(sf::FloatRect bounds) { bounds_ = bounds; }

  void set_font(const sf::Font* font) { font_ = font; }

  void set_playhead(std::optional<music::Tick> tick) { playhead_ = tick; }

  void set_active_track(int track) {
    active_track_ = std::clamp(track, music::min_track, music::max_track);
    selected_.clear();
  }

  int active_track() const { return active_track_; }

  std::optional<int> mouse_preview_pitch() const { return mouse_preview_pitch_; }

  void set_pressed_pitches(std::set<int> pitches) {
    pressed_pitches_ = std::move(pitches);
  }

  PianoCursor cursor_at(sf::Vector2f pos) const {
    if (drag_ && drag_->mode == DragMode::Resize) {
      return PianoCursor::SizeHorizontal;
    }
    if (!sequence_ || !bounds_.contains(pos) || erasing_) {
      return PianoCursor::Arrow;
    }
    if (const auto id = hit_test(pos)) {
      if (const auto note = sequence_->find(*id)) {
        if (on_resize_edge(note_rect(*note), pos)) {
          return PianoCursor::SizeHorizontal;
        }
      }
    }
    return PianoCursor::Arrow;
  }

  void handle_mouse_press(sf::Vector2f pos, sf::Mouse::Button button) {
    if (!bounds_.contains(pos)) {
      return;
    }

    if (button == sf::Mouse::Button::Right) {
      if (!sequence_) {
        return;
      }
      erasing_ = true;
      erase_at(pos);
      return;
    }

    if (button != sf::Mouse::Button::Left) {
      return;
    }

    if (v_scroll_track().contains(pos)) {
      scroll_drag_ = ScrollDrag::Vertical;
      set_v_scroll_from_y(pos.y);
      return;
    }
    if (h_scroll_track().contains(pos)) {
      scroll_drag_ = ScrollDrag::Horizontal;
      set_h_scroll_from_x(pos.x);
      return;
    }

    if (!sequence_) {
      return;
    }

    const bool ctrl = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::LControl) ||
                      sf::Keyboard::isKeyPressed(sf::Keyboard::Key::RControl);

    if (const auto id = hit_test(pos)) {
      const auto note = sequence_->find(*id);
      if (!note) {
        return;
      }
      mouse_preview_pitch_ = note->pitch;
      paste_tick_ = note->start;
      paste_pitch_ = note->pitch;

      if (ctrl) {
        if (!selected_.insert(*id).second) {
          selected_.erase(*id);
        }
      } else if (!selected_.contains(*id)) {
        selected_ = {*id};
      }

      if (on_resize_edge(note_rect(*note), pos) && selected_.size() == 1) {
        drag_ = DragState{DragMode::Resize, *id, note->start, note->duration,
                          note->pitch, pos, {}};
        return;
      }

      std::vector<GrabbedNote> grabbed;
      for (const auto sel : selected_) {
        if (const auto n = sequence_->find(sel)) {
          grabbed.push_back({sel, n->start, n->duration, n->pitch});
        }
      }
      drag_ = DragState{DragMode::Move, *id, note->start, note->duration,
                        note->pitch, pos, std::move(grabbed)};
      return;
    }

    const auto content = content_bounds();
    if (pos.x < content.position.x + key_width && content.contains(pos)) {
      mouse_preview_pitch_ = pitch_at(pos.y);
      return;
    }

    if (!grid_bounds().contains(pos)) {
      return;
    }

    paste_tick_ = tick_at(pos.x);
    paste_pitch_ = pitch_at(pos.y);
    if (!ctrl) {
      selected_.clear();
    }
    drag_ = DragState{DragMode::Select, 0, 0, 0, 0, pos, {}};
    select_box_ = sf::FloatRect{pos, {0.f, 0.f}};
  }

  void handle_mouse_release(sf::Mouse::Button button) {
    if (button == sf::Mouse::Button::Right) {
      erasing_ = false;
      return;
    }
    if (button != sf::Mouse::Button::Left) {
      return;
    }

    if (drag_ && drag_->mode == DragMode::Select && sequence_) {
      const float dx = select_box_ ? select_box_->size.x : 0.f;
      const float dy = select_box_ ? select_box_->size.y : 0.f;
      if (std::abs(dx) < select_threshold && std::abs(dy) < select_threshold) {
        const music::Note note{.start = tick_at(drag_->grab_pos.x),
                               .pitch = pitch_at(drag_->grab_pos.y),
                               .duration = default_duration,
                               .velocity = 100,
                               .track = active_track_};
        mouse_preview_pitch_ = note.pitch;
        if (const auto id = sequence_->add(note)) {
          selected_ = {*id};
        }
      } else {
        apply_marquee_selection(*select_box_);
      }
    }

    drag_.reset();
    select_box_.reset();
    scroll_drag_ = ScrollDrag::None;
    mouse_preview_pitch_.reset();
  }

  void handle_mouse_move(sf::Vector2f pos) {
    if (scroll_drag_ == ScrollDrag::Vertical) {
      set_v_scroll_from_y(pos.y);
      return;
    }
    if (scroll_drag_ == ScrollDrag::Horizontal) {
      set_h_scroll_from_x(pos.x);
      return;
    }

    if (!sequence_) {
      return;
    }

    if (erasing_) {
      erase_at(pos);
      return;
    }

    const auto content = content_bounds();
    if (mouse_preview_pitch_ && !drag_ && content.contains(pos) &&
        pos.x < content.position.x + key_width) {
      mouse_preview_pitch_ = pitch_at(pos.y);
      return;
    }

    if (!drag_) {
      return;
    }

    if (drag_->mode == DragMode::Select) {
      select_box_ = normalize_rect(drag_->grab_pos, pos);
      apply_marquee_selection(*select_box_);
      return;
    }

    const float dx = pos.x - drag_->grab_pos.x;
    const auto tick_delta = static_cast<music::Tick>(
        std::llround(dx / px_per_beat_ * music::ticks_per_beat));

    if (drag_->mode == DragMode::Resize) {
      const auto current = sequence_->find(drag_->id);
      if (!current) {
        drag_.reset();
        return;
      }
      music::Note updated = *current;
      updated.duration =
          std::max(snap, snap_tick(drag_->grab_duration + tick_delta));
      sequence_->update(drag_->id, updated);
      mouse_preview_pitch_ = updated.pitch;
      return;
    }

    const float dy = pos.y - drag_->grab_pos.y;
    const int pitch_delta = -static_cast<int>(std::lround(dy / row_height()));
    for (const auto& grabbed : drag_->grabbed) {
      const auto current = sequence_->find(grabbed.id);
      if (!current) {
        continue;
      }
      music::Note updated = *current;
      updated.start =
          snap_tick(std::max<music::Tick>(0, grabbed.start + tick_delta));
      updated.pitch = std::clamp(grabbed.pitch + pitch_delta, music::min_pitch,
                                 music::max_pitch);
      sequence_->update(grabbed.id, updated);
    }
    if (const auto primary = sequence_->find(drag_->id)) {
      mouse_preview_pitch_ = primary->pitch;
      paste_tick_ = primary->start;
      paste_pitch_ = primary->pitch;
    }
  }

  bool handle_edit_key(sf::Keyboard::Key key, bool ctrl) {
    if (!sequence_) {
      return false;
    }
    if (ctrl && key == sf::Keyboard::Key::A) {
      selected_.clear();
      for (const auto& entry : sequence_->entries()) {
        if (entry.note.track == active_track_) {
          selected_.insert(entry.id);
        }
      }
      return true;
    }
    if (ctrl && key == sf::Keyboard::Key::C) {
      copy_selection();
      return true;
    }
    if (ctrl && key == sf::Keyboard::Key::V) {
      paste_clipboard();
      return true;
    }
    if (ctrl && key == sf::Keyboard::Key::X) {
      copy_selection();
      delete_selection();
      return true;
    }
    if (key == sf::Keyboard::Key::Delete ||
        key == sf::Keyboard::Key::Backspace) {
      delete_selection();
      return true;
    }
    return false;
  }

  void handle_scroll(float delta, bool shift, bool ctrl) {
    const int steps = delta > 0.f ? 1 : -1;

    if (ctrl) {
      px_per_beat_ =
          std::clamp(px_per_beat_ * (delta > 0.f ? 1.1f : 0.9f), 12.f, 160.f);
      return;
    }

    if (shift) {
      const auto beat_shift =
          static_cast<music::Tick>(steps) * (music::ticks_per_beat / 2);
      view_start_ = std::clamp(view_start_ - beat_shift,
                               music::Tick{0}, max_view_start());
      return;
    }

    top_pitch_ =
        std::clamp(top_pitch_ + steps, min_top_pitch(), max_top_pitch());
  }

  void update(float dt) {
    constexpr float fade_seconds = 0.18f;
    for (auto& fading : fading_) {
      fading.age += dt;
      fading.alpha = std::clamp(1.f - fading.age / fade_seconds, 0.f, 1.f);
    }
    std::erase_if(fading_, [](const FadingNote& note) {
      return note.age >= fade_seconds;
    });
  }

  void draw(sf::RenderTarget& target) const {
    sf::RectangleShape background(bounds_.size);
    background.setPosition(bounds_.position);
    background.setFillColor(sf::Color(28, 28, 34));
    target.draw(background);

    const auto content = content_bounds();
    const float rh = row_height();
    for (int row = 0; row < visible_rows_; ++row) {
      const int pitch = top_pitch_ - row;
      if (pitch < music::min_pitch || pitch > music::max_pitch) {
        continue;
      }

      const float key_y = content.position.y + row * rh;
      const bool pressed = is_key_pressed(pitch);
      const bool black = is_black_key(pitch);

      sf::RectangleShape key{{key_width, rh}};
      key.setPosition({content.position.x, key_y});
      if (pressed) {
        key.setFillColor(black ? sf::Color(95, 95, 110)
                               : sf::Color(150, 150, 160));
      } else {
        key.setFillColor(black ? sf::Color(40, 40, 48)
                               : sf::Color(220, 220, 230));
      }
      key.setOutlineThickness(1.f);
      key.setOutlineColor(pressed ? sf::Color(70, 120, 180)
                                  : sf::Color(20, 20, 24));
      target.draw(key);

      if (pressed) {
        sf::RectangleShape inset{{key_width - 4.f, std::max(2.f, rh - 4.f)}};
        inset.setPosition({content.position.x + 2.f, key_y + 2.f});
        inset.setFillColor(black ? sf::Color(70, 70, 85)
                                 : sf::Color(125, 125, 135));
        target.draw(inset);
      }

      if (font_ != nullptr && rh >= 12.f && !black) {
        const auto name = pitch_name(pitch);
        sf::Text label(*font_, name, rh >= 18.f ? 12u : 10u);
        label.setFillColor(pressed ? sf::Color(80, 80, 90)
                                   : sf::Color(120, 120, 130));
        const auto text_bounds = label.getLocalBounds();
        label.setOrigin({text_bounds.position.x + text_bounds.size.x * 0.5f,
                         text_bounds.position.y + text_bounds.size.y * 0.5f});
        label.setPosition(
            {content.position.x + key_width - 14.f, key_y + rh * 0.5f});
        label.setRotation(sf::degrees(-90.f));
        target.draw(label);
      }

      sf::RectangleShape lane{
          {std::max(0.f, content.size.x - key_width), rh}};
      lane.setPosition(
          {content.position.x + key_width, content.position.y + row * rh});
      if (pressed) {
        lane.setFillColor(black ? sf::Color(45, 50, 65) : sf::Color(50, 55, 70));
      } else {
        lane.setFillColor(black ? sf::Color(30, 30, 38) : sf::Color(34, 34, 42));
      }
      target.draw(lane);
    }

    const auto grid = grid_bounds();
    const auto end_tick =
        view_start_ + static_cast<music::Tick>(std::llround(
                          (grid.size.x / px_per_beat_) * music::ticks_per_beat));
    const auto first_beat = view_start_ / music::ticks_per_beat;
    const auto last_beat = end_tick / music::ticks_per_beat + 1;

    for (music::Tick beat = first_beat; beat <= last_beat; ++beat) {
      const auto tick = beat * music::ticks_per_beat;
      const float x =
          grid.position.x +
          static_cast<float>(tick - view_start_) * px_per_beat_ /
              static_cast<float>(music::ticks_per_beat);
      if (x < grid.position.x || x > grid.position.x + grid.size.x) {
        continue;
      }
      sf::RectangleShape line{{1.f, grid.size.y}};
      line.setPosition({x, grid.position.y});
      line.setFillColor(beat % 4 == 0 ? sf::Color(80, 80, 100)
                                      : sf::Color(55, 55, 68));
      target.draw(line);
    }

    if (sequence_) {
      for (const auto& entry : sequence_->entries()) {
        if (entry.note.track == active_track_) {
          continue;
        }
        const auto rect = note_rect(entry.note);
        if (rect.position.x + rect.size.x < grid.position.x ||
            rect.position.x > grid.position.x + grid.size.x) {
          continue;
        }
        const auto [fill, outline] = track_colors(entry.note.track, true);
        draw_rounded_rect(target, rect, note_radius(rect), fill, outline);
      }
      for (const auto& entry : sequence_->entries()) {
        if (entry.note.track != active_track_) {
          continue;
        }
        const auto rect = note_rect(entry.note);
        if (rect.position.x + rect.size.x < grid.position.x ||
            rect.position.x > grid.position.x + grid.size.x) {
          continue;
        }
        auto [fill, outline] = track_colors(entry.note.track, false);
        if (selected_.contains(entry.id)) {
          fill = sf::Color(std::min(255, fill.r + 40),
                           std::min(255, fill.g + 40),
                           std::min(255, fill.b + 40));
          outline = sf::Color(255, 255, 255);
        }
        draw_rounded_rect(target, rect, note_radius(rect), fill, outline);
      }
    }

    if (select_box_ && drag_ && drag_->mode == DragMode::Select) {
      sf::RectangleShape box(select_box_->size);
      box.setPosition(select_box_->position);
      box.setFillColor(sf::Color(120, 170, 255, 40));
      box.setOutlineThickness(1.f);
      box.setOutlineColor(sf::Color(160, 200, 255));
      target.draw(box);
    }

    for (const auto& fading : fading_) {
      auto fill = sf::Color(80, 160, 220);
      auto outline = sf::Color(140, 210, 255);
      fill.a = static_cast<std::uint8_t>(220.f * fading.alpha);
      outline.a = static_cast<std::uint8_t>(255.f * fading.alpha);
      const float shrink = (1.f - fading.alpha) * 4.f;
      sf::FloatRect rect{
          {fading.rect.position.x + shrink, fading.rect.position.y + shrink * 0.5f},
          {std::max(1.f, fading.rect.size.x - 2.f * shrink),
           std::max(1.f, fading.rect.size.y - shrink)}};
      draw_rounded_rect(target, rect, note_radius(rect), fill, outline);
    }

    if (playhead_) {
      const float x =
          grid.position.x +
          static_cast<float>(*playhead_ - view_start_) * px_per_beat_ /
              static_cast<float>(music::ticks_per_beat);
      if (x >= grid.position.x && x <= grid.position.x + grid.size.x) {
        sf::RectangleShape line{{2.f, grid.size.y}};
        line.setPosition({x, grid.position.y});
        line.setFillColor(sf::Color(255, 90, 90));
        target.draw(line);
      }
    }

    draw_scrollbars(target);
  }

private:
  static constexpr float key_width = 72.f;
  static constexpr float resize_handle = 8.f;
  static constexpr float corner_radius = 4.f;
  static constexpr float scrollbar_size = 12.f;
  static constexpr float select_threshold = 5.f;
  static constexpr music::Tick snap = music::ticks_per_beat / 4;
  static constexpr music::Tick default_duration = music::ticks_per_beat;

  enum class ScrollDrag { None, Vertical, Horizontal };

  struct GrabbedNote {
    music::NoteId id = 0;
    music::Tick start = 0;
    music::Tick duration = default_duration;
    int pitch = 60;
  };

  static std::string pitch_name(int pitch) {
    static constexpr std::array names{"C",  "C#", "D",  "D#", "E",  "F",
                                      "F#", "G",  "G#", "A",  "A#", "B"};
    const int octave = pitch / 12;
    char buffer[8];
    std::snprintf(buffer, sizeof(buffer), "%s%d",
                  names[static_cast<std::size_t>(pitch % 12)], octave);
    return buffer;
  }

  enum class DragMode { Move, Resize, Select };

  struct DragState {
    DragMode mode = DragMode::Move;
    music::NoteId id = 0;
    music::Tick grab_start = 0;
    music::Tick grab_duration = default_duration;
    int grab_pitch = 60;
    sf::Vector2f grab_pos;
    std::vector<GrabbedNote> grabbed;
  };

  struct FadingNote {
    sf::FloatRect rect;
    float age = 0.f;
    float alpha = 1.f;
  };

  static float note_radius(sf::FloatRect rect) {
    return std::min({corner_radius, rect.size.x * 0.5f, rect.size.y * 0.5f});
  }

  static void draw_rounded_rect(sf::RenderTarget& target,
                                sf::FloatRect rect,
                                float radius,
                                sf::Color fill,
                                sf::Color outline) {
    if (radius < 0.5f) {
      sf::RectangleShape shape(rect.size);
      shape.setPosition(rect.position);
      shape.setFillColor(fill);
      shape.setOutlineThickness(1.f);
      shape.setOutlineColor(outline);
      target.draw(shape);
      return;
    }

    constexpr unsigned points_per_corner = 8;
    const unsigned count = points_per_corner * 4;
    sf::ConvexShape shape(count);

    const float x = rect.position.x;
    const float y = rect.position.y;
    const float w = rect.size.x;
    const float h = rect.size.y;
    const float left = x + radius;
    const float right = x + w - radius;
    const float top = y + radius;
    const float bottom = y + h - radius;
    constexpr float pi = std::numbers::pi_v<float>;

    auto set_corner = [&](unsigned index_base, float cx, float cy,
                          float start_angle) {
      for (unsigned i = 0; i < points_per_corner; ++i) {
        const float t =
            static_cast<float>(i) / static_cast<float>(points_per_corner - 1);
        const float angle = start_angle + t * (pi * 0.5f);
        shape.setPoint(index_base + i,
                       {cx + std::cos(angle) * radius,
                        cy + std::sin(angle) * radius});
      }
    };

    set_corner(0, right, top, -pi * 0.5f);
    set_corner(points_per_corner, right, bottom, 0.f);
    set_corner(points_per_corner * 2, left, bottom, pi * 0.5f);
    set_corner(points_per_corner * 3, left, top, pi);

    shape.setFillColor(fill);
    shape.setOutlineThickness(1.f);
    shape.setOutlineColor(outline);
    target.draw(shape);
  }

  void erase_at(sf::Vector2f pos) {
    if (!sequence_) {
      return;
    }
    if (const auto id = hit_test(pos)) {
      if (const auto note = sequence_->find(*id)) {
        fading_.push_back(FadingNote{note_rect(*note)});
        selected_.erase(*id);
        sequence_->remove(*id);
      }
    }
  }

  static sf::FloatRect normalize_rect(sf::Vector2f a, sf::Vector2f b) {
    const float left = std::min(a.x, b.x);
    const float top = std::min(a.y, b.y);
    return {{left, top}, {std::abs(b.x - a.x), std::abs(b.y - a.y)}};
  }

  static bool rects_intersect(sf::FloatRect a, sf::FloatRect b) {
    return a.position.x < b.position.x + b.size.x &&
           a.position.x + a.size.x > b.position.x &&
           a.position.y < b.position.y + b.size.y &&
           a.position.y + a.size.y > b.position.y;
  }

  void apply_marquee_selection(sf::FloatRect box) {
    selected_.clear();
    if (!sequence_ || box.size.x < 1.f || box.size.y < 1.f) {
      return;
    }
    for (const auto& entry : sequence_->entries()) {
      if (entry.note.track != active_track_) {
        continue;
      }
      if (rects_intersect(box, note_rect(entry.note))) {
        selected_.insert(entry.id);
      }
    }
  }

  void copy_selection() {
    clipboard_.clear();
    if (!sequence_) {
      return;
    }
    for (const auto id : selected_) {
      if (const auto note = sequence_->find(id)) {
        clipboard_.push_back(*note);
      }
    }
  }

  void paste_clipboard() {
    if (!sequence_ || clipboard_.empty()) {
      return;
    }
    music::Tick min_start = clipboard_.front().start;
    int min_pitch = clipboard_.front().pitch;
    for (const auto& note : clipboard_) {
      min_start = std::min(min_start, note.start);
      min_pitch = std::min(min_pitch, note.pitch);
    }

    selected_.clear();
    for (const auto& note : clipboard_) {
      music::Note copy = note;
      copy.start = snap_tick(std::max<music::Tick>(
          0, paste_tick_ + (note.start - min_start)));
      copy.pitch = std::clamp(paste_pitch_ + (note.pitch - min_pitch),
                              music::min_pitch, music::max_pitch);
      copy.track = active_track_;
      if (const auto id = sequence_->add(copy)) {
        selected_.insert(*id);
      }
    }
    if (!clipboard_.empty()) {
      paste_tick_ += music::ticks_per_beat;
    }
  }

  void delete_selection() {
    if (!sequence_ || selected_.empty()) {
      return;
    }
    for (const auto id : selected_) {
      if (const auto note = sequence_->find(id)) {
        fading_.push_back(FadingNote{note_rect(*note)});
        sequence_->remove(id);
      }
    }
    selected_.clear();
  }

  bool on_resize_edge(sf::FloatRect rect, sf::Vector2f pos) const {
    const float edge = rect.position.x + rect.size.x;
    return pos.x >= edge - resize_handle && pos.x <= edge + 2.f &&
           pos.y >= rect.position.y && pos.y <= rect.position.y + rect.size.y;
  }

  sf::FloatRect content_bounds() const {
    return {{bounds_.position.x, bounds_.position.y},
            {std::max(0.f, bounds_.size.x - scrollbar_size),
             std::max(0.f, bounds_.size.y - scrollbar_size)}};
  }

  sf::FloatRect grid_bounds() const {
    const auto content = content_bounds();
    return {{content.position.x + key_width, content.position.y},
            {std::max(0.f, content.size.x - key_width), content.size.y}};
  }

  float row_height() const {
    return content_bounds().size.y /
           static_cast<float>(std::max(1, visible_rows_));
  }

  int min_top_pitch() const {
    return music::min_pitch + visible_rows_ - 1;
  }

  int max_top_pitch() const { return music::max_pitch; }

  music::Tick visible_ticks() const {
    const auto grid = grid_bounds();
    return static_cast<music::Tick>(std::llround(
        (grid.size.x / std::max(1.f, px_per_beat_)) * music::ticks_per_beat));
  }

  music::Tick max_view_start() const {
    const auto visible = visible_ticks();
    const auto song = sequence_ ? sequence_->length() : 0;
    const auto span =
        std::max({song + music::ticks_per_beat * 4, visible * 2,
                  music::ticks_per_beat * 16});
    return std::max<music::Tick>(0, span - visible);
  }

  sf::FloatRect v_scroll_track() const {
    const auto content = content_bounds();
    return {{bounds_.position.x + bounds_.size.x - scrollbar_size,
             content.position.y},
            {scrollbar_size, content.size.y}};
  }

  sf::FloatRect h_scroll_track() const {
    const auto content = content_bounds();
    return {{content.position.x + key_width,
             bounds_.position.y + bounds_.size.y - scrollbar_size},
            {std::max(0.f, content.size.x - key_width), scrollbar_size}};
  }

  sf::FloatRect v_scroll_thumb() const {
    const auto track = v_scroll_track();
    const int range = std::max(1, max_top_pitch() - min_top_pitch());
    const float thumb_h =
        std::clamp(track.size.y * static_cast<float>(visible_rows_) /
                       static_cast<float>(music::max_pitch - music::min_pitch + 1),
                   24.f, track.size.y);
    const float travel = std::max(0.f, track.size.y - thumb_h);
    const float t = static_cast<float>(max_top_pitch() - top_pitch_) /
                    static_cast<float>(range);
    return {{track.position.x, track.position.y + t * travel},
            {track.size.x, thumb_h}};
  }

  sf::FloatRect h_scroll_thumb() const {
    const auto track = h_scroll_track();
    const auto max_start = std::max<music::Tick>(1, max_view_start());
    const auto visible = std::max<music::Tick>(1, visible_ticks());
    const float thumb_w = std::clamp(
        track.size.x * static_cast<float>(visible) /
            static_cast<float>(max_start + visible),
        24.f, track.size.x);
    const float travel = std::max(0.f, track.size.x - thumb_w);
    const float t = static_cast<float>(view_start_) / static_cast<float>(max_start);
    return {{track.position.x + t * travel, track.position.y},
            {thumb_w, track.size.y}};
  }

  void set_v_scroll_from_y(float y) {
    const auto track = v_scroll_track();
    const auto thumb = v_scroll_thumb();
    const float travel = std::max(0.f, track.size.y - thumb.size.y);
    if (travel <= 0.f) {
      return;
    }
    const float t =
        std::clamp((y - track.position.y - thumb.size.y * 0.5f) / travel, 0.f, 1.f);
    const int range = max_top_pitch() - min_top_pitch();
    top_pitch_ = max_top_pitch() - static_cast<int>(std::lround(t * range));
    top_pitch_ = std::clamp(top_pitch_, min_top_pitch(), max_top_pitch());
  }

  void set_h_scroll_from_x(float x) {
    const auto track = h_scroll_track();
    const auto thumb = h_scroll_thumb();
    const float travel = std::max(0.f, track.size.x - thumb.size.x);
    if (travel <= 0.f) {
      view_start_ = 0;
      return;
    }
    const float t =
        std::clamp((x - track.position.x - thumb.size.x * 0.5f) / travel, 0.f, 1.f);
    view_start_ = static_cast<music::Tick>(std::llround(t * max_view_start()));
    view_start_ = snap_tick(std::max<music::Tick>(0, view_start_));
  }

  void draw_scrollbars(sf::RenderTarget& target) const {
    auto draw_bar = [&](sf::FloatRect track, sf::FloatRect thumb) {
      sf::RectangleShape bar(track.size);
      bar.setPosition(track.position);
      bar.setFillColor(sf::Color(24, 24, 30));
      target.draw(bar);
      sf::RectangleShape knob(thumb.size);
      knob.setPosition(thumb.position);
      knob.setFillColor(sf::Color(90, 90, 110));
      target.draw(knob);
    };
    draw_bar(v_scroll_track(), v_scroll_thumb());
    draw_bar(h_scroll_track(), h_scroll_thumb());

    sf::RectangleShape corner{{scrollbar_size, scrollbar_size}};
    corner.setPosition({bounds_.position.x + bounds_.size.x - scrollbar_size,
                        bounds_.position.y + bounds_.size.y - scrollbar_size});
    corner.setFillColor(sf::Color(22, 22, 28));
    target.draw(corner);
  }

  music::Tick snap_tick(music::Tick tick) const {
    if (tick < 0) {
      return 0;
    }
    return (tick / snap) * snap;
  }

  int pitch_at(float y) const {
    const float local = y - content_bounds().position.y;
    const int row = static_cast<int>(std::floor(local / row_height()));
    return std::clamp(top_pitch_ - row, music::min_pitch, music::max_pitch);
  }

  music::Tick tick_at(float x) const {
    const auto grid = grid_bounds();
    const float local = x - grid.position.x;
    const double beats = local / px_per_beat_;
    const auto ticks = static_cast<music::Tick>(
                           std::llround(beats * music::ticks_per_beat)) +
                       view_start_;
    return snap_tick(std::max<music::Tick>(0, ticks));
  }

  sf::FloatRect note_rect(const music::Note& note) const {
    const auto grid = grid_bounds();
    const float x =
        grid.position.x +
        static_cast<float>(note.start - view_start_) * px_per_beat_ /
            static_cast<float>(music::ticks_per_beat);
    const float w = static_cast<float>(note.duration) * px_per_beat_ /
                    static_cast<float>(music::ticks_per_beat);
    const float y = content_bounds().position.y +
                    static_cast<float>(top_pitch_ - note.pitch) * row_height();
    return {{x, y}, {std::max(4.f, w), std::max(4.f, row_height() - 1.f)}};
  }

  std::optional<music::NoteId> hit_test(sf::Vector2f pos) const {
    if (!sequence_) {
      return std::nullopt;
    }
    for (const auto& entry : sequence_->entries()) {
      if (entry.note.track != active_track_) {
        continue;
      }
      if (note_rect(entry.note).contains(pos)) {
        return entry.id;
      }
    }
    return std::nullopt;
  }

  static std::pair<sf::Color, sf::Color> track_colors(int track, bool ghost) {
    sf::Color fill;
    sf::Color outline;
    switch (std::clamp(track, music::min_track, music::max_track)) {
      case 1:
        fill = sf::Color(220, 140, 70);
        outline = sf::Color(255, 190, 120);
        break;
      case 2:
        fill = sf::Color(160, 100, 220);
        outline = sf::Color(200, 150, 255);
        break;
      default:
        fill = sf::Color(80, 160, 220);
        outline = sf::Color(140, 210, 255);
        break;
    }
    if (ghost) {
      fill.a = 70;
      outline.a = 90;
    }
    return {fill, outline};
  }

  bool is_black_key(int pitch) const {
    switch (pitch % 12) {
      case 1:
      case 3:
      case 6:
      case 8:
      case 10:
        return true;
      default:
        return false;
    }
  }

  bool is_key_pressed(int pitch) const {
    if (mouse_preview_pitch_ && *mouse_preview_pitch_ == pitch) {
      return true;
    }
    return pressed_pitches_.contains(pitch);
  }

  music::Sequence* sequence_ = nullptr;
  const sf::Font* font_ = nullptr;
  sf::FloatRect bounds_{};
  float px_per_beat_ = 56.f;
  int top_pitch_ = 84;
  int visible_rows_ = 24;
  int active_track_ = 0;
  music::Tick view_start_ = 0;
  std::optional<DragState> drag_;
  ScrollDrag scroll_drag_ = ScrollDrag::None;
  std::optional<music::Tick> playhead_;
  std::optional<int> mouse_preview_pitch_;
  std::set<int> pressed_pitches_;
  std::set<music::NoteId> selected_;
  std::vector<music::Note> clipboard_;
  std::optional<sf::FloatRect> select_box_;
  music::Tick paste_tick_ = 0;
  int paste_pitch_ = 60;
  bool erasing_ = false;
  std::vector<FadingNote> fading_;
};

}  // namespace notecraft::gui
