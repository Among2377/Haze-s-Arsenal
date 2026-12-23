#pragma once
#include <optional>
namespace ufg {
// A desired state rather than a queue of animations. Two presses cancel out.
struct DeferredPosture {
    std::optional<bool> target;
    bool ready=false;
    void press(bool current){target=!target.value_or(current);}
    void completed(){ready=target.has_value();}
    void cancel(){target.reset();ready=false;}
    std::optional<bool> take(bool current){
        if(!ready)return {};
        auto result=target;cancel();
        if(result&&*result!=current)return result;
        return {};
    }
};
}
