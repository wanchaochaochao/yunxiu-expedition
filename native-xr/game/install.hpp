#pragma once
#include <android/asset_manager.h>
#include <sys/stat.h>
#include <memory>
#include <fstream>
#include <sstream>
#include <vector>
#include <cstdio>
#include <stdexcept>

// Unpack to app-private storage because the existing map loader uses mmap,
// ifstream and seeks. Replace one complete file at a time, never a live mmap.
inline void installExpedition(AAssetManager* apk,const std::string& root,bool startup=false){
    using File=std::unique_ptr<AAsset,decltype(&AAsset_close)>;
    File list(AAssetManager_open(apk,"map/files.txt",AASSET_MODE_BUFFER),AAsset_close);
    if(!list)return; // Development APK deployed with the map alongside it.
    auto bytes=static_cast<const char*>(AAsset_getBuffer(list.get()));
    if(!bytes)throw std::runtime_error("Could not read map manifest");
    std::istringstream entries(std::string(bytes,AAsset_getLength64(list.get())));
    std::vector<char> block(1024*1024);
    std::string name,version;
    int64_t length;
    while(entries>>name>>length>>version){
        if(name.find('/')!=std::string::npos || name[0]=='.' || length<=0)throw std::runtime_error("Invalid map manifest");
        if(startup && name!="edge.frag.spv" && name!="edge.vert.spv")continue;
        std::string path=root+name,tmp=path+".unpack",tag=path+".version",old;
        struct stat st{};
        std::ifstream(tag)>>old;
        if(old==version && stat(path.c_str(),&st)==0 && st.st_size==length)continue;
        File file(AAssetManager_open(apk,("map/"+name).c_str(),AASSET_MODE_STREAMING),AAsset_close);
        if(!file || length!=AAsset_getLength64(file.get()))throw std::runtime_error("Missing packaged asset "+name);
        std::ofstream dst(tmp,std::ios::binary|std::ios::trunc);
        int64_t total=0;
        while(dst && total<length){
            int n=AAsset_read(file.get(),block.data(),block.size());
            if(n<=0)break;
            dst.write(block.data(),n);total+=n;
        }
        dst.close();
        if(!dst || total!=length || std::rename(tmp.c_str(),path.c_str())!=0){
            std::remove(tmp.c_str());
            throw std::runtime_error("Map extraction failed. Check free space for "+name);
        }
        std::ofstream(tag)<<version;
    }
}
