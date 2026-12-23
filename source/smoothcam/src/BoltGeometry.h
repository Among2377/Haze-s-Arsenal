#pragma once
#include "../../shared/ReticleColors.h"
#include <vector>
#include <cmath>
#include <algorithm>
#include <array>
#include <cstring>
#include <cstddef>
namespace hazeBoltShape {
struct Vertex { float x,y,z,u,v,nx,ny,nz,r,g,b,a; };
static_assert(sizeof(Vertex)==48);
inline unsigned cleanStyle(unsigned s){return std::min(s,6u);}
inline float cleanScale(float s){return std::isfinite(s)?std::clamp(s,.5f,3.f):1.f;}
struct Builder {
 std::vector<Vertex> vertices;
 float width=1.2f,color=1;
 hazeReticle::RGB tint{1,1,1};
 Vertex point(float x,float y){return {x/27.f,-y/27.f,0,0,0,0,0,1,color*tint.r,color*tint.g,color*tint.b,1};}
 void triangle(float ax,float ay,float bx,float by,float cx,float cy){
  vertices.push_back(point(ax,ay));vertices.push_back(point(bx,by));vertices.push_back(point(cx,cy));
 }
 void line(float ax,float ay,float bx,float by){
  auto length=std::hypot(bx-ax,by-ay);if(length<.001f)return;
  auto dx=-(by-ay)*width/(2*length),dy=(bx-ax)*width/(2*length);
  triangle(ax+dx,ay+dy,ax-dx,ay-dy,bx+dx,by+dy);
  triangle(bx+dx,by+dy,ax-dx,ay-dy,bx-dx,by-dy);
 }
 void arc(float r,float start,float end){
  int segments=std::max(2,int(std::ceil((end-start)/5.f)));
  for(int i=0;i<segments;++i){
   float a=(start+(end-start)*i/segments)*.01745329252f;
   float b=(start+(end-start)*(i+1)/segments)*.01745329252f;
   line(r*std::cos(a),r*std::sin(a),r*std::cos(b),r*std::sin(b));
  }
 }
 void dot(float x,float y,float radius){
  // Outline layer also expands the dots.
  float r=radius+(color==0?.55f:0);
  for(int i=0;i<24;++i){float a=i*.2617993878f,b=(i+1)*.2617993878f;
   triangle(x,y,x+r*std::cos(a),y+r*std::sin(a),x+r*std::cos(b),y+r*std::sin(b));}
 }
 void arms(float inner,float outer){line(-outer,0,-inner,0);line(inner,0,outer,0);line(0,-outer,0,-inner);line(0,inner,0,outer);}
 void shape(unsigned s){
  switch(s){
   case 1:arc(23,0,360);line(-23,0,23,0);line(0,-23,0,23);break;
   case 2:arms(6,24);dot(0,0,1);break;
   case 3:arc(17,0,360);arms(7,24);break;
   case 4:line(-27,0,27,0);line(0,-27,0,27);for(float d:{-16.f,-8.f,8.f,16.f}){dot(d,0,1.6f);dot(0,d,1.6f);}break;
   case 5:for(int i=0;i<4;++i)arc(18,17+90.f*i,73+90.f*i);arms(22,27);dot(0,0,1.5f);break;
   case 6:line(-7,5,0,-2);line(0,-2,7,5);line(-25,0,-12,0);line(12,0,25,0);line(0,10,0,27);line(-4,15,4,15);line(-6,22,6,22);break;
  }
 }
};
inline std::vector<Vertex> geometry(unsigned s,unsigned color=0){
 Builder b;b.tint=hazeReticle::color(color);if(s<1||s>6)return b.vertices;
 b.width=2.3f;b.color=0;b.shape(s);b.width=1.2f;b.color=1;b.shape(s);return b.vertices;
}
template<class T> T read(const void* p,std::size_t offset){T value;std::memcpy(&value,static_cast<const std::byte*>(p)+offset,sizeof(T));return value;}
template<class T> void write(void* p,std::size_t offset,T value){std::memcpy(static_cast<std::byte*>(p)+offset,&value,sizeof(T));}
// Borrowed ABI views, not owning C++ objects. No original object is modified.
struct alignas(16) DrawProxy {
 std::array<std::byte,0x60> drawer{},buffer{};
 std::array<float,16> matrix{};
 DrawProxy(const void* src,const void* vb,const float* transform,void* gpu,unsigned count,float scale){
  std::memcpy(drawer.data(),src,drawer.size());std::memcpy(buffer.data(),vb,buffer.size());
  std::memcpy(matrix.data(),transform,64);
  write(drawer.data(),0x28,buffer.data());write(buffer.data(),0x38,gpu);
  write(buffer.data(),0,unsigned(sizeof(Vertex)));write(buffer.data(),4,count);write(buffer.data(),8,4u);
  for(unsigned i=0;i<8;++i)matrix[i]*=cleanScale(scale);
 }
};
}
