#pragma once
#include <uiautomation.h>
struct Automation {
    IUIAutomation* api{};
    IUIAutomationElement* chevron{};
    bool invoke(IUIAutomationElement* element) {
        IUIAutomationInvokePattern* pattern{};
        if (!element || FAILED(element->GetCurrentPatternAs(UIA_InvokePatternId,
              __uuidof(IUIAutomationInvokePattern),(void**)&pattern)) || !pattern) return false;
        HRESULT result=pattern->Invoke();
        pattern->Release();
        return SUCCEEDED(result);
    }
    IUIAutomationElementArray* find(HWND host,PROPERTYID property,const WCHAR* text) {
        IUIAutomationElement* root{};
        if (!api || !host || FAILED(api->ElementFromHandle(host,&root)) || !root) return nullptr;
        IUIAutomationCondition* condition{};
        VARIANT filter{};
        filter.vt=VT_BSTR;
        filter.bstrVal=SysAllocString(text);
        api->CreatePropertyCondition(property,filter,&condition);
        SysFreeString(filter.bstrVal);
        IUIAutomationElementArray* nodes{};
        if (condition) {
            root->FindAll(TreeScope_Descendants,condition,&nodes);
            condition->Release();
        }
        root->Release();
        return nodes;
    }
    bool init() {
        if (FAILED(CoCreateInstance(__uuidof(CUIAutomation),nullptr,CLSCTX_INPROC_SERVER,
             __uuidof(IUIAutomation),(void**)&api))) return false;
        auto buttons=find(FindWindowW(L"Shell_TrayWnd",nullptr),UIA_ClassNamePropertyId,L"SystemTray.NormalButton");
        if (!buttons) return false;
        int n{};
        buttons->get_Length(&n);
        for (int i=0;i<n;++i) {
            IUIAutomationElement* b{};
            if (FAILED(buttons->GetElement(i,&b)) || !b) continue;
            BSTR id{};
            b->get_CurrentAutomationId(&id);
            RECT r{};
            b->get_CurrentBoundingRectangle(&r);
            bool match=id && !wcscmp(id,L"SystemTrayIcon") && (r.right-r.left)<=MulDiv(36,GetDpiForSystem(),96);
            SysFreeString(id);
            if (match) { chevron=b; break; }
            b->Release();
        }
        buttons->Release();
        return chevron!=nullptr;
    }
    void clear() {
        if (chevron) chevron->Release();
        if (api) api->Release();
        api=nullptr;
        chevron=nullptr;
    }
};
