#pragma once
#include <Geode/Geode.hpp>
#include <functional>

// "Run this in a moment." It uses the game's own clock, which keeps running no matter which
// screen is showing. (Timers hung on a screen stop while another screen is on top, which is
// what made the first scan sit on "Getting ready" until you pressed Try again.)
namespace timer {

class Task : public cocos2d::CCObject {
public:
    std::function<void()> m_fn;

    void fire(float) {
        auto fn = std::move(m_fn);
        cocos2d::CCDirector::get()->getScheduler()->unscheduleSelector(schedule_selector(Task::fire), this);
        this->autorelease();
        if (fn) fn();
    }
};

inline void after(float delay, std::function<void()> fn) {
    auto task = new Task();
    task->m_fn = std::move(fn);
    cocos2d::CCDirector::get()->getScheduler()->scheduleSelector(
        schedule_selector(Task::fire), task, 0.f, 0u, delay, false);
}

}
