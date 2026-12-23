#pragma once
#include <string>
#include <string_view>
#include <optional>
namespace ufg {
inline std::string jsonString(std::string_view text) {
    constexpr char hex[]="0123456789abcdef";std::string out="\"";
    for(unsigned char c:text) {
        if(c=='"'||c=='\\'){out+='\\';out+=static_cast<char>(c);}
        else if(c<32){out+="\\u00";out+=hex[c>>4];out+=hex[c&15];}
        else out+=static_cast<char>(c);
    }
    out+='"';return out;
}
struct VisibilityLease {
    bool owned=false,saved=false;
    void capture(bool visible){saved=visible;owned=true;}
    std::optional<bool> release(){if(!owned)return {};owned=false;return saved;}
};
}
