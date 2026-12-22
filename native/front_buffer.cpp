// SPDX-License-Identifier: GPL-2.0-only
#include "front_buffer.h"
#include <SDL_syswm.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <drm_fourcc.h>
#include <sys/mman.h>
#include <atomic>
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace vrx {
namespace {
void require(bool ok,const std::string& what){if(!ok)throw std::runtime_error(what+": "+std::strerror(errno));}
struct Property {uint32_t id;uint64_t value;uint32_t flags;};
using Properties=std::map<std::string,Property>;
Properties properties(int fd,uint32_t plane){
 Properties out;auto p=drmModeObjectGetProperties(fd,plane,DRM_MODE_OBJECT_PLANE);
 require(p,"DRM plane properties");
 for(uint32_t i=0;i<p->count_props;++i){auto prop=drmModeGetProperty(fd,p->props[i]);if(prop){out[prop->name]={prop->prop_id,p->prop_values[i],prop->flags};drmModeFreeProperty(prop);}}
 drmModeFreeObjectProperties(p);return out;
}
struct Buffer {
 int fd;uint32_t handle=0,fb=0,pitch=0;int w,h;size_t size=0;void* data=MAP_FAILED;
 Buffer(int device,int width,int height,uint32_t format):fd(device),w(width),h(height){
  try {
   drm_mode_create_dumb create{};create.width=w;create.height=h;create.bpp=32;
   require(drmIoctl(fd,DRM_IOCTL_MODE_CREATE_DUMB,&create)==0,"Create scanout buffer");
   handle=create.handle;pitch=create.pitch;size=create.size;
   uint32_t handles[4]={handle},pitches[4]={pitch},offsets[4]={};
   require(drmModeAddFB2(fd,w,h,format,handles,pitches,offsets,&fb,0)==0,"Register scanout buffer");
   drm_mode_map_dumb map{};map.handle=handle;require(drmIoctl(fd,DRM_IOCTL_MODE_MAP_DUMB,&map)==0,"Map scanout buffer");
   data=mmap(nullptr,size,PROT_READ|PROT_WRITE,MAP_SHARED,fd,map.offset);require(data!=MAP_FAILED,"mmap scanout buffer");
   std::memset(data,0,size);
  }catch(...){release();throw;}
 }
 void release(){if(data!=MAP_FAILED){munmap(data,size);data=MAP_FAILED;}if(fb){drmModeRmFB(fd,fb);fb=0;}if(handle){drm_mode_destroy_dumb d{};d.handle=handle;drmIoctl(fd,DRM_IOCTL_MODE_DESTROY_DUMB,&d);handle=0;}}
 ~Buffer(){release();}
};
struct Plane {uint32_t id=0;Properties props;};
constexpr const char* geometry[]={"FB_ID","CRTC_ID","SRC_X","SRC_Y","SRC_W","SRC_H","CRTC_X","CRTC_Y","CRTC_W","CRTC_H"};
void add(drmModeAtomicReq* req,const Plane& p,const char* name,uint64_t value){
 auto it=p.props.find(name);if(it==p.props.end())throw std::runtime_error(std::string("Missing DRM property ")+name);
 require(drmModeAtomicAddProperty(req,p.id,it->second.id,value)>=0,"Add DRM property");
}
void position(drmModeAtomicReq* req,const Plane& p,uint32_t crtc,const Buffer& b,int x,int y,int w,int h){
 const uint64_t values[]={b.fb,crtc,0,0,uint64_t(b.w)<<16,uint64_t(b.h)<<16,uint64_t(x),uint64_t(y),uint64_t(w),uint64_t(h)};
 for(size_t i=0;i<std::size(geometry);++i)add(req,p,geometry[i],values[i]);
}
using Request=std::unique_ptr<drmModeAtomicReq,decltype(&drmModeAtomicFree)>;
Request request(){Request r(drmModeAtomicAlloc(),drmModeAtomicFree);require(bool(r),"Allocate atomic request");return r;}
}

struct FrontBufferDisplay::Impl {
 int fd=-1,w=0,h=0;uint32_t crtc=0;Plane video_plane,ui_plane;
 std::unique_ptr<Buffer> video,ui;SDL_Surface* surface=nullptr;SDL_Renderer* renderer=nullptr;
 bool active=false,stretch=false;uint64_t ui_z=0;
 ~Impl(){
  if(active){
   // Restore SDL's still-live bootstrap framebuffer before freeing ours.
   try {auto r=request();for(auto* p:{&video_plane,&ui_plane}){for(auto name:geometry)add(r.get(),*p,name,p->props.at(name).value);if(p==&ui_plane)add(r.get(),*p,"zpos",p->props.at("zpos").value);}
    if(drmModeAtomicCommit(fd,r.get(),0,nullptr))std::cerr<<"Front buffer plane restore failed: "<<std::strerror(errno)<<std::endl;
   }catch(const std::exception& e){std::cerr<<e.what()<<std::endl;}
  }
  if(renderer)SDL_DestroyRenderer(renderer);
  if(surface)SDL_FreeSurface(surface);
 }
 void configure(const Buffer& b){
  int dw=w,dh=h,x=0,y=0;
  if(!stretch){if(w*3>h*4){dw=h*4/3;x=(w-dw)/2;}else{dh=w*3/4;y=(h-dh)/2;}}
  auto r=request();position(r.get(),video_plane,crtc,b,x,y,dw,dh);position(r.get(),ui_plane,crtc,*ui,0,0,w,h);add(r.get(),ui_plane,"zpos",ui_z);
  require(drmModeAtomicCommit(fd,r.get(),DRM_MODE_ATOMIC_TEST_ONLY,nullptr)==0,"Test front buffer planes");
  require(drmModeAtomicCommit(fd,r.get(),0,nullptr)==0,"Activate front buffer planes");active=true;
 }
};

FrontBufferDisplay::FrontBufferDisplay(SDL_Window* window):impl_(std::make_unique<Impl>()){
 auto& s=*impl_;SDL_SysWMinfo info{};SDL_VERSION(&info.version);
 if(!SDL_GetWindowWMInfo(window,&info)||info.subsystem!=SDL_SYSWM_KMSDRM)throw std::runtime_error("--front-buffer requires SDL KMSDRM");
 s.fd=info.info.kmsdrm.drm_fd;
 require(s.fd>=0&&drmSetClientCap(s.fd,DRM_CLIENT_CAP_ATOMIC,1)==0,"Enable atomic DRM");
 auto resources=drmModeGetResources(s.fd);require(resources,"DRM resources");
 int crtc_index=-1;
 for(int i=0;i<resources->count_crtcs;++i){auto c=drmModeGetCrtc(s.fd,resources->crtcs[i]);if(c){if(c->mode_valid&&c->buffer_id){if(s.crtc){drmModeFreeCrtc(c);drmModeFreeResources(resources);throw std::runtime_error("Front buffer requires one active CRTC");}s.crtc=c->crtc_id;s.w=c->mode.hdisplay;s.h=c->mode.vdisplay;crtc_index=i;}drmModeFreeCrtc(c);}}
 drmModeFreeResources(resources);if(crtc_index<0)throw std::runtime_error("No active SDL scanout");
 auto planes=drmModeGetPlaneResources(s.fd);require(planes,"DRM planes");
 std::vector<Plane> overlays;
 for(uint32_t i=0;i<planes->count_planes;++i){auto p=drmModeGetPlane(s.fd,planes->planes[i]);if(!p)continue;
  if(p->possible_crtcs&(1u<<crtc_index)){
   auto props=properties(s.fd,p->plane_id);bool video_format=false,ui_format=false;
   for(uint32_t j=0;j<p->count_formats;++j){video_format|=p->formats[j]==DRM_FORMAT_XBGR8888;ui_format|=p->formats[j]==DRM_FORMAT_ARGB8888;}
   if(props.count("type")&&props.at("type").value==DRM_PLANE_TYPE_PRIMARY&&p->crtc_id==s.crtc&&video_format)s.video_plane={p->plane_id,std::move(props)};
   else if(props.count("type")&&props.at("type").value==DRM_PLANE_TYPE_OVERLAY&&!p->crtc_id&&ui_format)overlays.push_back({p->plane_id,std::move(props)});
  }drmModeFreePlane(p);
 }drmModeFreePlaneResources(planes);
 if(!s.video_plane.id||!s.video_plane.props.count("zpos"))throw std::runtime_error("No compatible primary plane");
 s.ui_z=s.video_plane.props.at("zpos").value+1;
 for(auto& p:overlays)if(p.props.count("zpos")&&(!(p.props.at("zpos").flags&DRM_MODE_PROP_IMMUTABLE)||p.props.at("zpos").value==s.ui_z)){s.ui_plane=std::move(p);break;}
 if(!s.ui_plane.id)throw std::runtime_error("No compatible UI overlay plane");
 int uw=std::min(s.w,960),uh=std::max(1,s.h*uw/s.w);
 s.ui=std::make_unique<Buffer>(s.fd,uw,uh,DRM_FORMAT_ARGB8888);
 s.video=std::make_unique<Buffer>(s.fd,720,576,DRM_FORMAT_XBGR8888);
 // Blend text into cacheable RAM; reading DMA/write-combined memory is slow.
 s.surface=SDL_CreateRGBSurfaceWithFormat(0,uw,uh,32,SDL_PIXELFORMAT_ARGB8888);
 if(!s.surface)throw std::runtime_error(SDL_GetError());
 s.renderer=SDL_CreateSoftwareRenderer(s.surface);if(!s.renderer)throw std::runtime_error(SDL_GetError());
 s.configure(*s.video);
 std::cout<<"FRONT BUFFER active: CRTC="<<s.crtc<<" video_plane="<<s.video_plane.id<<" ui_plane="<<s.ui_plane.id<<" output="<<s.w<<'x'<<s.h<<" UI="<<uw<<'x'<<uh<<" persistent scanout, no per-strip page flips"<<std::endl;
}
FrontBufferDisplay::~FrontBufferDisplay()=default;
SDL_Renderer* FrontBufferDisplay::renderer()const{return impl_->renderer;}
void FrontBufferDisplay::upload(const PreviewMailbox::Image& image){
 auto& s=*impl_;
 if(image.w<=0||image.h<=0||image.w>4096||image.h>4096||image.y0<0||image.y1<image.y0||image.y1>image.h||image.pixels.size()<size_t(image.w)*image.h*4)throw std::runtime_error("Invalid front buffer image");
 bool resize=s.video->w!=image.w||s.video->h!=image.h;
 std::unique_ptr<Buffer> next;if(resize)next=std::make_unique<Buffer>(s.fd,image.w,image.h,DRM_FORMAT_XBGR8888);
 auto& b=resize?*next:*s.video;
 for(int y=resize?0:image.y0;y<(resize?image.h:image.y1);++y)std::memcpy(static_cast<uint8_t*>(b.data)+size_t(y)*b.pitch,image.pixels.data()+size_t(y)*image.w*4,size_t(image.w)*4);
 std::atomic_thread_fence(std::memory_order_seq_cst);
 if(resize){s.configure(b);s.video.swap(next);}
}
void FrontBufferDisplay::layout(bool stretch){if(impl_->stretch!=stretch){impl_->stretch=stretch;impl_->configure(*impl_->video);}}
void FrontBufferDisplay::blank(){std::memset(impl_->video->data,0,impl_->video->size);std::atomic_thread_fence(std::memory_order_seq_cst);}
void FrontBufferDisplay::flush(){
 auto& s=*impl_;SDL_RenderFlush(s.renderer);
 for(int y=0;y<s.ui->h;++y)std::memcpy(static_cast<uint8_t*>(s.ui->data)+size_t(y)*s.ui->pitch,
     static_cast<uint8_t*>(s.surface->pixels)+size_t(y)*s.surface->pitch,size_t(s.ui->w)*4);
 std::atomic_thread_fence(std::memory_order_seq_cst);
}
}
