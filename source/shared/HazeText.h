#pragma once
#include <cstddef>
#include <format>
#include <fstream>
#include <string>
#include <unordered_map>

// H4: user-facing text of the native code. The built-in Korean text is also the lookup key
// (gettext style), so call sites keep their wording. An optional Data/SKSE/Plugins/HazeText.txt (UTF-8, one
// "원문<TAB>번역" per line, '#' comments) replaces individual strings, e.g. for an English edition; the list of keys is
// project/text/HazeText_ko.txt (project/text/extract_text.py). Loaded once on the main thread at kDataLoaded and
// read-only afterwards; without the file every call returns its argument after one empty-table check.
namespace hazeText {
inline std::unordered_map<std::string,std::string> table;
// The file keeps C escapes as written in the source (\n, \t, \", \\); decode them on both sides of the tab.
inline std::string unescape(const std::string& s){
 std::string out;out.reserve(s.size());
 for(std::size_t i=0;i<s.size();++i){
  if(s[i]!='\\'||i+1>=s.size()){out+=s[i];continue;}
  const char c=s[++i];out+=c=='n'?'\n':c=='t'?'\t':c;
 }
 return out;
}
inline std::size_t load(const char* path="Data/SKSE/Plugins/HazeText.txt"){
 table.clear();std::ifstream in(path,std::ios::binary);std::string line;
 while(std::getline(in,line)){
  if(!line.empty()&&line.back()=='\r')line.pop_back();
  if(line.rfind("\xEF\xBB\xBF",0)==0)line.erase(0,3);
  if(line.empty()||line.front()=='#')continue;
  const auto tab=line.find('\t');if(tab==std::string::npos||tab==0||tab+1>=line.size())continue;
  table.insert_or_assign(unescape(line.substr(0,tab)),unescape(line.substr(tab+1)));
 }
 return table.size();
}
inline const char* tr(const char* text){
 if(!text)return "";   // never hand a null to a string constructor
 if(table.empty())return text;
 const auto found=table.find(text);return found==table.end()?text:found->second.c_str();
}
// translated std::format pattern. The built-in pattern is the key; a translation whose
// placeholders do not fit the arguments falls back to it instead of throwing out of a game callback.
template<class... A> std::string format(const char* key,A&&... args){
 try{return std::vformat(tr(key),std::make_format_args(args...));}
 catch(const std::format_error&){return std::vformat(key,std::make_format_args(args...));}
}
}
#define HZT(text) ::hazeText::tr(text)
#define HZF(text,...) ::hazeText::format(text,__VA_ARGS__)
// Marks a literal that is translated later through HZT(variable); listed by project/text/extract_text.py.
#define HZK(text) text
