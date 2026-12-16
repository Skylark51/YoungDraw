#include "win_theme.h"
#include "win_editor_files.h"
#include "cdxml.h"
#include "win_dialogs.h"
#include "win_editor_state.h"
#include "win_editor_tabs.h"
#include "win_editor_text.h"
#include "win_storage.h"
#include <commdlg.h>
#include <fstream>

namespace yd::editor {

std::string readFile(const std::wstring& path){std::ifstream f(fs::path(path),std::ios::binary|std::ios::ate);if(!f)throw std::runtime_error("파일을 열 수 없습니다.");auto n=f.tellg();if(n<0||n>64*1024*1024)throw std::runtime_error("파일은 64 MB까지 지원합니다.");std::string s(size_t(n),0);f.seekg(0);if(!f.read(s.data(),n))throw std::runtime_error("파일을 읽을 수 없습니다.");return s;}
void writeFile(const std::wstring& path,const std::string& data){storage::writeAtomic(path,data);}
std::optional<std::wstring> fileDialog(bool save,int type,std::wstring initial){
    const wchar_t* extension=type==6?L"tif":type==5?L"png":type==1?L"svg":L"cdxml";
    wchar_t path[32768]{};
    if(save){
        fs::path suggested=type==1||type==2?L"structure":L"drawing";
        if(!filePath.empty()){
            suggested=fs::path(filePath);
            // Explicit destinations still take precedence; otherwise keep exports beside the document.
            if(!initial.empty())suggested=suggested.filename();
        }
        if(type==7)suggested=suggested.parent_path()/(suggested.stem().wstring()+L"-공유");
        suggested.replace_extension(std::wstring(L".")+extension);
        wcscpy_s(path,suggested.c_str());
    }
    OPENFILENAMEW f{};
    f.lStructSize=sizeof(f);f.hwndOwner=win;f.lpstrFile=path;f.nMaxFile=32768;
    f.lpstrFilter=type==6?L"TIFF 이미지\0*.tif;*.tiff\0\0":type==5?L"PNG 이미지 (투명 배경)\0*.png\0\0":type==1?L"SVG 벡터 그림\0*.svg\0\0":(type==2||save)?L"ChemDraw / YoungDraw CDXML\0*.cdxml\0\0":type==4?L"구조 / 이미지\0*.ydraw;*.cdxml;*.gif;*.png;*.jpg;*.jpeg\0\0":type==3?L"이미지 (GIF, PNG, JPEG)\0*.gif;*.png;*.jpg;*.jpeg\0\0":L"YoungDraw / ChemDraw XML\0*.ydraw;*.cdxml\0YoungDraw 문서\0*.ydraw\0ChemDraw XML\0*.cdxml\0\0";
    f.lpstrDefExt=extension;
    if(save)f.lpstrTitle=type==7?L"외부 공유용 CDXML":type==6?L"TIFF 내보내기":type==5?L"PNG 내보내기":type==1?L"SVG 내보내기":type==2?L"CDXML 내보내기":L"문서 저장";
    f.lpstrInitialDir=initial.empty()?nullptr:initial.c_str();
    f.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    if(save?appearance::saveFileDialog(f):appearance::openFileDialog(f))return std::wstring(path);
    return {};
}
std::vector<std::wstring> openDocumentFiles(){
    std::vector<wchar_t> buffer(65536);OPENFILENAMEW f{};f.lStructSize=sizeof(f);f.hwndOwner=win;
    f.lpstrFile=buffer.data();f.nMaxFile=DWORD(buffer.size());f.lpstrFilter=L"YoungDraw / ChemDraw XML\0*.ydraw;*.cdxml\0\0";
    f.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_FILEMUSTEXIST|OFN_ALLOWMULTISELECT;
    if(!appearance::openFileDialog(f))return {};
    std::wstring first=buffer.data();const wchar_t* cursor=buffer.data()+first.size()+1;
    if(!*cursor)return {first};
    std::vector<std::wstring> paths;while(*cursor){std::wstring name=cursor;paths.push_back((fs::path(first)/name).wstring());cursor+=name.size()+1;}return paths;
}

void openDocuments(const std::vector<std::wstring>& paths){
    if(paths.empty()||!finishInline(true))return;

    std::wstring failures;
    for(const auto& path:paths){
        try{
            const auto fullPath=fs::absolute(path).lexically_normal();
            size_t index=0;
            for(;index<documents.size();++index){
                const auto& currentPath=index==activeDocument?filePath:documents[index].path;
                if(!currentPath.empty()&&_wcsicmp(fs::absolute(currentPath).lexically_normal().c_str(),fullPath.c_str())==0)
                    break;
            }
            if(index<documents.size()){
                switchDocumentTab(index);
                continue;
            }

            auto imported=fromCdxml(readFile(path));
            newDocumentTab(std::move(imported),path);
            status=L"문서를 새 탭에서 열었습니다.";
            if(!doc.importWarnings.empty()){
                std::wstring warnings=L"지원하지 않는 XML 객체는 CDXML 저장 시 보존됩니다. 미리보기와 SVG에는 일부 객체가 생략될 수 있습니다.\n\n";
                for(size_t i=0;i<std::min(size_t(12),doc.importWarnings.size());++i)
                    warnings+=ui::wide(doc.importWarnings[i])+L"\n";
                appearance::messageBox(win,warnings.c_str(),L"CDXML 호환성 보고서",MB_OK|MB_ICONINFORMATION);
            }
        }catch(const std::exception& e){
            failures+=L"\n"+fs::path(path).filename().wstring()+L" — "+ui::wide(e.what())+L"\n";
        }
    }
    if(!failures.empty()){
        const auto message=L"다음 파일을 열 수 없습니다.\n"+failures;
        appearance::messageBox(win,message.c_str(),L"문서 열기",MB_OK|MB_ICONWARNING);
    }
}

} // namespace yd::editor
