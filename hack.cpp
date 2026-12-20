#include <dlfcn.h>
#include <cstdint>
#include <cstddef>
#include <cinttypes>
#include <thread>
#include <mutex>
#include <vector>
#include <chrono>
#include <cmath>
#include <android/log.h>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  "yrzx", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "yrzx", __VA_ARGS__)

// ========== 1. 类名 / 偏移（全部来自 dump.cs） ==========
#define NS_KF        "KF"
#define CLS_KFENGINE "KFEngine"
#define CLS_KFSCENE  "KFScene"
#define CLS_KFACTOR  "KFActor"
#define CLS_MODEL    "ActorModel"
#define CLS_T3D      "Transform3D"
#define CLS_ATTR     "AttributesBase"

#define FLD_ENGINE_CURRENT "<Current>k__BackingField"

#define OFF_ENGINE_SCENE        0x58
#define OFF_ENGINE_MAINPLAYER   0x118
#define OFF_ENGINE_LOCALID      0x168
#define OFF_SCENE_ACTORLIST     0x110
#define OFF_SCENE_LINKEDHEAD    0x120
#define OFF_ACTOR_ISACTIVE      0x58
#define OFF_ACTOR_MODEL         0x88
#define OFF_ACTOR_TRANSFORM     0xe0
#define OFF_ACTOR_NEXT          0x150
#define OFF_MODEL_ISDEAD        0xd1
#define OFF_MODEL_GROUPID       0x280
#define OFF_MODEL_NAME          0x238
#define OFF_T3D_POS             0x30

#define ATTR_HP     111
#define ATTR_MAX_HP 119

// ========== 2. il2cpp 绑定 ==========
#define FN(ret,name,args) static ret (*p_##name) args;

FN(void*, il2cpp_domain_get, (void));
FN(void*, il2cpp_domain_assembly_open, (void*, const char*));
FN(void*, il2cpp_assembly_get_image, (void*));
FN(void*, il2cpp_class_from_name, (void*, const char*, const char*));
FN(void*, il2cpp_class_get_field_from_name, (void*, const char*));
FN(void,  il2cpp_field_static_get_value, (void*, void*));
FN(void*, il2cpp_class_get_method_from_name, (void*, const char*, int));
FN(void*, il2cpp_runtime_invoke, (void*, void*, void**, void**));

static bool il2cpp_bind(){
    static bool ok = []{
        p_il2cpp_domain_get                 = (decltype(p_il2cpp_domain_get))dlsym(RTLD_DEFAULT, "il2cpp_domain_get");
        p_il2cpp_domain_assembly_open       = (decltype(p_il2cpp_domain_assembly_open))dlsym(RTLD_DEFAULT, "il2cpp_domain_assembly_open");
        p_il2cpp_assembly_get_image         = (decltype(p_il2cpp_assembly_get_image))dlsym(RTLD_DEFAULT, "il2cpp_assembly_get_image");
        p_il2cpp_class_from_name            = (decltype(p_il2cpp_class_from_name))dlsym(RTLD_DEFAULT, "il2cpp_class_from_name");
        p_il2cpp_class_get_field_from_name  = (decltype(p_il2cpp_class_get_field_from_name))dlsym(RTLD_DEFAULT, "il2cpp_class_get_field_from_name");
        p_il2cpp_field_static_get_value     = (decltype(p_il2cpp_field_static_get_value))dlsym(RTLD_DEFAULT, "il2cpp_field_static_get_value");
        p_il2cpp_class_get_method_from_name = (decltype(p_il2cpp_class_get_method_from_name))dlsym(RTLD_DEFAULT, "il2cpp_class_get_method_from_name");
        p_il2cpp_runtime_invoke             = (decltype(p_il2cpp_runtime_invoke))dlsym(RTLD_DEFAULT, "il2cpp_runtime_invoke");
        return p_il2cpp_domain_get && p_il2cpp_class_from_name && p_il2cpp_runtime_invoke;
    }();
    return ok;
}

static void* g_images[32];
static int   g_imgCount = 0;

static void init_images(){
    static const char* names[] = {
        "Assembly-CSharp","morefun.kfengine.runtime","morefun.kfgame.runtime",
        "morefun.kfengine.define","morefun.lockstep.Runtime","morefun.scene.Runtime",
        "Assembly-CSharp-firstpass","morefun.UCTA.Runtime","Morefun.UC.Core.Runtime",
        "morefun.CommonTool.Runtime"
    };
    void* dom = p_il2cpp_domain_get();
    for (auto n : names){
        void* a = p_il2cpp_domain_assembly_open(dom, n);
        if(!a) continue;
        void* im = p_il2cpp_assembly_get_image(a);
        if(im && g_imgCount < 32) g_images[g_imgCount++] = im;
    }
}

static void* find_class(const char* ns, const char* name){
    for(int i=0;i<g_imgCount;i++){
        void* k = p_il2cpp_class_from_name(g_images[i], ns, name);
        if(k) return k;
    }
    return nullptr;
}

static void* static_get(void* klass, const char* field){
    if(!klass) return nullptr;
    void* f = p_il2cpp_class_get_field_from_name(klass, field);
    if(!f) return nullptr;
    void* out = nullptr;
    p_il2cpp_field_static_get_value(f, &out);
    return out;
}

// ========== 3. 运行期缓存 ==========
struct R {
    void* kEngine; void* kScene; void* kActor; void* kModel; void* kT3d; void* kAttr; void* kCamera;
    void* mGetLongByID;
} R_;

static void resolve(){
    R_.kEngine = find_class(NS_KF, CLS_KFENGINE);
    R_.kScene  = find_class(NS_KF, CLS_KFSCENE);
    R_.kActor  = find_class(NS_KF, CLS_KFACTOR);
    R_.kModel  = find_class(NS_KF, CLS_MODEL);
    R_.kT3d    = find_class(NS_KF, CLS_T3D);
    R_.kAttr   = find_class(NS_KF, CLS_ATTR);
    R_.kCamera = find_class("UnityEngine", "Camera");
    if(R_.kAttr) R_.mGetLongByID = p_il2cpp_class_get_method_from_name(R_.kAttr, "GetLongByID", 1);
    LOGI("resolve engine=%p scene=%p actor=%p model=%p t3d=%p attr=%p cam=%p GetLongByID=%p",
         R_.kEngine, R_.kScene, R_.kActor, R_.kModel, R_.kT3d, R_.kAttr, R_.kCamera, R_.mGetLongByID);
}

static bool read_hp(void* model, int64_t* hp, int64_t* maxhp){
    if(!model || !R_.mGetLongByID) return false;
    int32_t idx = ATTR_HP;    void* a[1] = { &idx };
    void* r = p_il2cpp_runtime_invoke(R_.mGetLongByID, model, a, nullptr);
    if(!r) return false;
    *hp = *(int64_t*)((char*)r + 0x10);
    idx = ATTR_MAX_HP; a[0] = &idx;
    r = p_il2cpp_runtime_invoke(R_.mGetLongByID, model, a, nullptr);
    if(!r) return false;
    *maxhp = *(int64_t*)((char*)r + 0x10);
    return true;
}

static void data_loop(){
    bool ready = false;
    auto lastLog = std::chrono::steady_clock::now();

    for(;;){
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        if(!il2cpp_bind()){ continue; }
        if(!ready){ init_images(); resolve(); ready = true; }

        void* engine = static_get(R_.kEngine, FLD_ENGINE_CURRENT);
        if(!engine) continue;
        void* scene = *(void**)((char*)engine + OFF_ENGINE_SCENE);
        if(!scene) continue;

        void* me = *(void**)((char*)engine + OFF_ENGINE_MAINPLAYER);
        int myGroup = -1;
        int64_t mhp = 0, mmhp = 0;
        if(me){
            void* mm = *(void**)((char*)me + OFF_ACTOR_MODEL);
            if(mm){
                myGroup = *(int32_t*)((char*)mm + OFF_MODEL_GROUPID);
                read_hp(mm, &mhp, &mmhp);
            }
        }

        int cnt = 0;
        void* p = *(void**)((char*)scene + OFF_SCENE_LINKEDHEAD);
        int guard = 0;
        while(p && guard++ < 2048){
            cnt++;
            p = *(void**)((char*)p + OFF_ACTOR_NEXT);
        }

        auto now = std::chrono::steady_clock::now();
        if(std::chrono::duration_cast<std::chrono::milliseconds>(now - lastLog).count() > 2000){
            lastLog = now;
            LOGI("me=%p group=%d hp=%lld/%lld actors=%d",
                 me, myGroup, (long long)mhp, (long long)mmhp, cnt);
        }
    }
}

__attribute__((constructor)) static void on_load(){
    std::thread([]{ std::this_thread::sleep_for(std::chrono::seconds(3)); data_loop(); }).detach();
}
