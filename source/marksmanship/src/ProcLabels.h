#pragma once
#include "../../shared/HazeText.h"
#include <array>
#include <string_view>
namespace haze::marksmanship {
// Confirmed notice allowlist; powers report their successful activation directly.
inline constexpr auto procLabels=[] {
    std::array<std::string_view,192> labels{};
    labels[10]=HZK("DMR 3연속 탄환 적중");
    labels[15]=HZK("서서 쏴 앉아 쏴가 적용 중입니다.");
    labels[40]=HZK("캐스킷 탄창이 발동되었습니다.");
    labels[51]=HZK("마르지 않는 탄창이 발동되었습니다.");
    labels[74]=HZK("히트 앤 런이 발동되었습니다.");
    labels[77]=HZK("C.Q.B.가 발동되었습니다.");
    labels[86]=HZK("런 앤 건이 발동되었습니다.");
    labels[91]=HZK("긴급 회피가 발동되었습니다.");
    labels[101]=HZK("C.Q.C가 발동되었습니다.");
    labels[103]=HZK("무빙 리로드가 발동되었습니다.");
    labels[106]=HZK("은밀 기동이 발동되었습니다.");
    labels[110]=HZK("위협 사격이 발동되었습니다.");
    labels[111]=HZK("쇼다운이 발동되었습니다.");
    labels[112]=HZK("데스페라도 적용 중");
    labels[142]=HZK("더블 탭이 발동되었습니다.");
    labels[164]=HZK("위도우메이커가 발동되었습니다.");
    labels[181]=HZK("포인트 블랭크가 발동되었습니다.");
    labels[184]=HZK("빨리 뽑기가 발동되었습니다.");
    labels[185]=HZK("카운터 블라스트가 발동되었습니다.");
    labels[186]=HZK("위치 헌터가 발동되었습니다.");
    labels[189]=HZK("붐스틱이 발동되었습니다.");
    labels[191]=HZK("양각대 효과 적용 중");   // (user wording); the core bipod crouch_still brace (not a perk; CenterNotices bipodNotice)
    return labels;
}();
}
