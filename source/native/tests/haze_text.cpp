// H4: optional text table (shared/HazeText.h).
#include "../../shared/HazeText.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
int main(){
 const char* korean="총기를 꺼낸 상태에서 사용하세요.";
 assert(hazeText::load("missing_HazeText_for_test.txt")==0);
 assert(hazeText::tr(korean)==korean);                         // no file: the same pointer, no copy
 assert(hazeText::tr(nullptr)!=nullptr&&*hazeText::tr(nullptr)==0);   // a null never reaches a string
 const char* path="haze_text_test.txt";
 {std::ofstream out(path,std::ios::binary);
  out<<"\xEF\xBB\xBF# comment\r\n";
  out<<korean<<"\tDraw your gun first.\r\n";
  out<<"줄\\n바꿈\tline\\nbreak\n";
  out<<"no tab line\n\tempty key\nempty value\t\n";}
 assert(hazeText::load(path)==2);
 assert(std::strcmp(HZT(korean),"Draw your gun first.")==0);
 assert(std::strcmp(HZT("줄\n바꿈"),"line\nbreak")==0);
 const char* other="다른 문구";assert(HZT(other)==other);   // untranslated keys keep their pointer
 std::remove(path);
 // translated format patterns. A table entry whose fields do not fit the arguments must fall back
 // to the built-in pattern instead of throwing std::format_error out of a game callback.
 assert(hazeText::load("missing_HazeText_for_test.txt")==0);
 assert(HZF("{} ({}회)","Quick Draw",3)=="Quick Draw (3회)");                 // no table: the Korean pattern
 {std::ofstream out(path,std::ios::binary);
  out<<"{} ({}회)\t{} (x{})\n";
  out<<"헤이즈의 보급품: {} {}발을 받았습니다.\tHaze's Supplies: received {} x{}.\n";
  out<<"사격술 {} / 100 · 진행 {:.2f}%\tMarksmanship {} / 100 - {:.2f}% {}\n";   // extra field: invalid for 2 arguments
  out<<"후킹: {} | 중앙 조준점 UI 준비: {}\tHooks: {:d} | UI: {}\n";}                    // wrong type for a string
 assert(hazeText::load(path)==4);
 assert(HZF("{} ({}회)","Quick Draw",3)=="Quick Draw (x3)");
 assert(HZF("헤이즈의 보급품: {} {}발을 받았습니다.","Pistol Ammo",120)=="Haze's Supplies: received Pistol Ammo x120.");
 assert(HZF("사격술 {} / 100 · 진행 {:.2f}%",42.f,12.345f)=="사격술 42 / 100 · 진행 12.35%");   // fell back
 assert(HZF("후킹: {} | 중앙 조준점 UI 준비: {}","ready","yes")=="후킹: ready | 중앙 조준점 UI 준비: yes");
 std::string labelText="Quick Draw";
 assert(HZF("{} ({}회)",labelText,std::string_view("x").size())=="Quick Draw (x1)");      // lvalue/temporary args
 std::remove(path);
 std::cout<<"haze text table passed\n";
}
