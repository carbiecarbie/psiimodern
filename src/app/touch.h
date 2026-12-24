// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "app/r4.h"
#include <span>
#include <string>
#include <vector>

// The buttons on the glass of a phone. They stand for the same pad bits, host
// actions and menu keys as a controller and follow the same rules.
namespace psii::app {
// The first eight are the bits of the pad and the next ones the host actions,
// in the order of the bindings.
enum TouchKey : unsigned { UpKey, DownKey, LeftKey, RightKey, AKey, BKey, CKey, StartKey,
                           FloorDownKey=BindingCount, FloorUpKey, ZoomKey, TouchCount,
                           SystemBack=TouchCount };       // Android's own Back, never drawn
Key menu_key(unsigned touch);

// What the screen on show gives each button. The rest are not drawn.
struct Offer {
    bool shown{},off{};
    std::string text;
};
using Offers=std::array<Offer,TouchCount>;
struct Playing {bool options{},enhanced{},bags{},map{};unsigned speed=1;};
Offers play_offers(Language,const Playing&);
Offers menu_offers(const Menu&);
Offers map_offers(Language);
Offers bag_offers(Language);

// Everything is measured in a seventieth of the shorter side, about one
// millimeter on a phone. `limit` keeps the buttons that size on a tablet.
struct TouchLayout {
    int w{},h{};
    double unit{};
    SDL_Rect picture{};             // the buttons never cover this part
    SDL_FRect pad{};
    std::array<SDL_FRect,TouchCount> at{};
    Offers offers;
    static constexpr unsigned Pad=TouchCount+1,Nothing=Pad+1;
    // The nearest control answers, so a thumb a little off still counts.
    unsigned hit(double x,double y) const;
    unsigned direction(double x,double y) const;     // one pad bit or none
};
// `holes` are the cameras and other parts of the window without a picture.
TouchLayout touch_layout(int w,int h,double limit,std::span<const SDL_Rect> holes,Offers);

class Fingers {
    enum class Role { Idle, Button, Pad, Lost };
    struct Finger {
        SDL_FingerID id{};
        Role role{};
        unsigned button{};
        bool on{};
    };
    std::vector<Finger> down;
    Navigation thumb;
    unsigned direction_{},tapped{};
    Key push(std::uint64_t now,bool suppress=false);
public:
    // Returns the control that this event pressed, or Nothing.
    unsigned event(const SDL_TouchFingerEvent&,const TouchLayout&,std::uint64_t now);
    // A held direction moves through a menu like the stick of a controller.
    Key repeat(std::uint64_t now,bool suppress);
    // The pad bits for one frame. A tap shorter than a frame still counts.
    unsigned bits();
    unsigned direction() const {return direction_;}
    bool held(unsigned button) const;
    // No finger counts again before it leaves the glass.
    void drop();
};
} // namespace psii::app
