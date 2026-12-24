#pragma once
#include <array>

namespace yd::editor::presets {
using Elements=std::array<BYTE,12>;
constexpr Elements defaults{1,6,7,8,9,17,25,26,27,29,23,28};
constexpr auto key=L"Software\\YoungDraw";

inline Elements& current(){
    static Elements saved=[]{
        Elements data{};
        DWORD size=sizeof(data);
        if(RegGetValueW(HKEY_CURRENT_USER,key,L"ElementPresets",RRF_RT_REG_BINARY,
                        nullptr,&data,&size)!=ERROR_SUCCESS||size!=sizeof(data))return defaults;
        for(auto n:data)if(n<1||n>118)return defaults;
        return data;
    }();
    return saved;
}

// Zero-based group and period. The two f-block rows start below group 3.
constexpr POINT cell(int n){
    if(n<=2)return {n==1?0:17,0};
    if(n<=18){
        int i=(n-3)%8;
        return {i<2?i:i+10,n<=10?1:2};
    }
    if(n<=54)return {(n-19)%18,n<=36?3:4};
    int i=(n-55)%32,row=n<=86?5:6;
    if(i>=2&&i<=16)return {i,row+2};
    return {i<2?i:i-14,row};
}
constexpr bool validTable(){
    bool used[9][18]{};
    for(int n=1;n<=118;++n){
        auto p=cell(n);
        if(p.x<0||p.x>=18||p.y<0||p.y>=9||used[p.y][p.x])return false;
        used[p.y][p.x]=true;
    }
    return true;
}
static_assert(validTable());

struct Edit {
    Elements draft=current();
    int selected=0;
    void refresh(HWND dialog){
        for(int i=0;i<12;++i){
            SetDlgItemTextW(dialog,100+i,ui::wide(symbol(draft[i])).c_str());
            CheckDlgButton(dialog,100+i,i==selected?BST_CHECKED:BST_UNCHECKED);
        }
    }
};

inline INT_PTR CALLBACK procedure(HWND dialog,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        SetWindowLongPtrW(dialog,DWLP_USER,lp);
        SetWindowTextW(dialog,L"원소 프리셋");
        auto control=[&](int id,const wchar_t* title,int x,int y,int w,int h,DWORD style=BS_PUSHBUTTON){
            RECT r{x,y,x+w,y+h};
            MapDialogRect(dialog,&r);
            bool label=id==0;
            HWND child=CreateWindowExW(0,label?L"STATIC":L"BUTTON",title,
                WS_CHILD|WS_VISIBLE|(label?SS_LEFT:WS_TABSTOP|style),r.left,r.top,
                r.right-r.left,r.bottom-r.top,dialog,HMENU(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
            SendMessageW(child,WM_SETFONT,WPARAM(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
        };
        control(0,L"바꿀 칸을 선택한 뒤 주기율표에서 원소를 누르세요.",8,8,380,13);
        for(int i=0;i<12;++i)
            control(100+i,L"",8+i%3*26,26+i/3*21,24,19,BS_CHECKBOX|BS_PUSHLIKE);
        control(120,L"기본값",8,117,76,19);
        for(int n=1;n<=118;++n){
            auto p=cell(n);
            control(300+n,ui::wide(symbol(n)).c_str(),96+p.x*21,
                    26+p.y*19+(p.y>=7?7:0),20,18);
        }
        control(IDOK,L"확인",366,212,52,18,BS_DEFPUSHBUTTON);
        control(IDCANCEL,L"취소",422,212,52,18);
        reinterpret_cast<Edit*>(lp)->refresh(dialog);
        return TRUE;
    }
    if(msg!=WM_COMMAND||HIWORD(wp)!=BN_CLICKED)return FALSE;
    auto& state=*reinterpret_cast<Edit*>(GetWindowLongPtrW(dialog,DWLP_USER));
    int id=LOWORD(wp);
    if(id==IDCANCEL){EndDialog(dialog,id);return TRUE;}
    if(id==IDOK){
        if(RegSetKeyValueW(HKEY_CURRENT_USER,key,L"ElementPresets",REG_BINARY,
                           state.draft.data(),sizeof(Elements))!=ERROR_SUCCESS){
            MessageBoxW(dialog,L"원소 설정을 저장하지 못했습니다.",L"YoungDraw",MB_ICONERROR);
            return TRUE;
        }
        current()=state.draft;
        EndDialog(dialog,id);
        return TRUE;
    }
    if(id>=100&&id<112)state.selected=id-100;
    else if(id==120)state.draft=defaults;
    else if(id>=301&&id<=418)state.draft[state.selected]=BYTE(id-300);
    else return FALSE;
    state.refresh(dialog);
    return TRUE;
}
}

namespace yd::editor {
void editElementPresets(){
    struct alignas(4) Template {DLGTEMPLATE dialog; WORD menu,windowClass,title;} form{};
    form.dialog.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER;
    form.dialog.cx=482;
    form.dialog.cy=238;
    presets::Edit state;
    if(DialogBoxIndirectParamW(GetModuleHandleW(nullptr),&form.dialog,win,
                               presets::procedure,LPARAM(&state))==-1)
        throw std::runtime_error("원소 프리셋 창을 열지 못했습니다.");
}
}
