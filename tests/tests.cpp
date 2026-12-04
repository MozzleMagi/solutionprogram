#include "model.h"
#include "diagram.h"
#include <iostream>
#include <cstring>
#include <cstdio>
#include <filesystem>
#include <stdexcept>
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
int main(){
    auto path=std::filesystem::temp_directory_path()/"solution-program-fixture.zip";
    try{
        const char* manifest=R"(<ImportExportXml><SolutionManifest><UniqueName>Demo</UniqueName><Version>1.2</Version><Managed>1</Managed><MissingDependencies><MissingDependency><Required schemaName="missing"/><Dependent schemaName="demo"/></MissingDependency></MissingDependencies></SolutionManifest></ImportExportXml>)";
        const char* xml=R"(<ImportExportXml><Entities><Entity><Name>demo</Name><EntityInfo><entity Name="demo"><LocalizedNames><LocalizedName description="Demo table" languagecode="1033"/></LocalizedNames><attributes><attribute PhysicalName="demo_name"><LogicalName>demo_name</LogicalName><displaynames><displayname description="Name" languagecode="1033"/></displaynames></attribute></attributes></entity></EntityInfo><SavedQueries><savedquery><Name>Demo view</Name><savedqueryid>demo-view</savedqueryid></savedquery></SavedQueries></Entity><Entity><Name>second</Name><EntityInfo><entity Name="second"><attributes><attribute PhysicalName="second_name"><LogicalName>second_name</LogicalName></attribute></attributes></entity></EntityInfo></Entity></Entities><EntityRelationships><EntityRelationship Name="demo_second"><ReferencedEntityName>demo</ReferencedEntityName><ReferencingEntityName>second</ReferencingEntityName></EntityRelationship></EntityRelationships><CustomAPIs><CustomAPI><UniqueName>demo_api</UniqueName><CustomAPIId>{abc}</CustomAPIId></CustomAPI></CustomAPIs><CustomAPIRequestParameters><CustomAPIRequestParameter><UniqueName>input</UniqueName><CustomAPIId>ABC</CustomAPIId></CustomAPIRequestParameter><CustomAPIRequestParameter><UniqueName>orphan</UniqueName><CustomAPIId>unknown</CustomAPIId></CustomAPIRequestParameter></CustomAPIRequestParameters><PluginAssemblies><PluginAssembly Name="Demo assembly"><PluginTypes><PluginType Name="Demo type"><SdkMessageProcessingSteps><SdkMessageProcessingStep Name="Demo step"><SdkMessageProcessingStepImages><SdkMessageProcessingStepImage Name="Demo image"/></SdkMessageProcessingStepImages></SdkMessageProcessingStep></SdkMessageProcessingSteps></PluginType></PluginTypes></PluginAssembly></PluginAssemblies></ImportExportXml>)";
        const char* flow=R"({"properties":{"definition":{"triggers":{"Manual":{"type":"Request"}},"actions":{"Condition":{"type":"If","actions":{"Yes":{"type":"Compose"}},"else":{"actions":{"No":{"type":"Compose"}}}},"Parallel":{"type":"Compose"},"After":{"type":"Compose","runAfter":{"Condition":["Succeeded"],"Parallel":["Failed"]}}}}}})";
        mz_zip_archive zip{};check(mz_zip_writer_init_heap(&zip,0,0),"zip init");
        auto add=[&](const char* n,const char* v){check(mz_zip_writer_add_mem(&zip,n,v,strlen(v),MZ_DEFAULT_COMPRESSION),"zip add");};
        add("solution.xml",manifest);add("customizations.xml",xml);add("Workflows/Test.json",flow);
        void* data=nullptr;size_t len=0;check(mz_zip_writer_finalize_heap_archive(&zip,&data,&len),"zip finish");mz_zip_writer_end(&zip);
        auto f=std::filesystem::path(path);
#ifdef _WIN32
        auto out=_wfopen(f.c_str(),L"wb");
#else
        auto out=fopen(f.c_str(),"wb");
#endif
        check(out!=nullptr,"fixture open");fwrite(data,1,len,out);fclose(out);mz_free(data);
        {
            Solution s(path);check(s.version=="1.2","manifest version");
            int id=-1,table=-1;bool missing=false,column=false;
            for(size_t i=0;i<s.items.size();i++){auto& x=s.items[i];if(x.category=="Cloud flows")id=int(i);if(x.category=="Tables"&&x.logical=="demo")table=int(i);if(x.category=="Columns"&&x.logical=="demo_name")column=true;if(x.category=="Missing dependencies")missing=true;}
            check(id>=0&&table>=0&&missing&&column,"component index");check(s.items[table].name=="Demo table","table label");
            auto find=[&](const char* cat,const char* name){for(size_t k=0;k<s.items.size();k++)if(s.items[k].category==cat&&s.items[k].logical==name)return int(k);throw std::runtime_error(name);};
            int second=find("Tables","second"), col1=find("Columns","demo_name"),col2=find("Columns","second_name");
            check(s.inScope(col1,table)&&!s.inScope(col1,second)&&!s.inScope(col1,-1),"table column ownership");
            check(s.inScope(col2,second)&&!s.inScope(col2,table),"second table column isolation");
            int rel=find("Relationships","demo_second");
            check(s.inScope(rel,table)&&s.inScope(rel,second)&&!s.inScope(rel,-1),"shared relationship ownership");
            check(s.inScope(find("Views","Demo view"),table),"table view ownership");
            int api=find("Custom APIs","demo_api"),param=find("Request parameters","input");
            check(s.inScope(param,api)&&!s.inScope(param,-1),"flat custom API ownership");
            check(s.inScope(find("Request parameters","orphan"),-1),"unresolved owner preserved");
            int assembly=find("Plug-ins","Demo assembly"),type=find("Plug-in types","Demo type"),step=find("Steps","Demo step"),image=find("Images","Demo image");
            check(s.inScope(type,assembly)&&s.inScope(step,type)&&s.inScope(image,step),"nested plug-in ownership");
            check(!s.inScope(image,assembly)&&!s.inScope(step,-1),"nested scopes are direct");
            auto j=s.flow(id);auto d=renderFlow(j);check(d.cards.size()==6,"all branches");check(d.frames.size()==3,"condition container and two branches");check(d.edges.size()>=4,"runAfter");
            auto folded=renderFlow(j,{"flow/Condition"});check(folded.cards.size()==4,"collapse");
            auto scopes=Json::parse(R"({"actions":{"Try":{"type":"Scope","actions":{"Step1":{"type":"Compose"},"Nested":{"type":"Scope","runAfter":{"Step1":["Succeeded"]},"actions":{"Inner":{"type":"Compose"}}}}},"Catch":{"type":"Scope","runAfter":{"Try":["Failed","TimedOut"]},"actions":{"Terminate":{"type":"Terminate"}}}}})");
            auto sd=renderFlow(scopes);
            auto card=[&](const char* name)->const Card&{for(auto& c:sd.cards)if(c.name==name)return c;throw std::runtime_error(name);};
            auto frame=[&](const char* owner)->const Frame&{for(auto& f:sd.frames)if(f.owner==owner&&f.title.empty())return f;throw std::runtime_error(owner);};
            auto inside=[](Rect a,Rect b){return a.x>=b.x&&a.y>=b.y&&a.x+a.w<=b.x+b.w&&a.y+a.h<=b.y+b.h;};
            auto tr=frame("flow/Try").rect, cr=frame("flow/Catch").rect;
            check(inside(card("Try").rect,tr)&&inside(card("Step1").rect,tr)&&inside(card("Inner").rect,tr),"Try owns header and nested actions");
            check(inside(card("Catch").rect,cr)&&inside(card("Terminate").rect,cr),"Catch owns header and actions");
            check(!inside(card("Terminate").rect,tr)&&tr.y+tr.h<cr.y,"separate scope boundaries");
            bool dependency=false;for(auto& e:sd.edges)if(e.y1==tr.y+tr.h&&e.y2==cr.y&&e.label.find("Failed")!=std::string::npos)dependency=true;
            check(dependency,"runAfter connects outer scope boundaries");
            auto collapsedScope=renderFlow(scopes,{"flow/Try"});check(collapsedScope.cards.size()==3&&collapsedScope.frames.size()==1,"collapse hides all nested actions");
            auto cycle=Json::parse(R"({"actions":{"A":{"runAfter":{"B":["Succeeded"]}},"B":{"runAfter":{"A":["Succeeded"]}}}})");
            check(!renderFlow(cycle).warnings.empty(),"cycle warning");
        }
        std::filesystem::remove(path);std::cout<<"Parser and layout tests passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";std::filesystem::remove(path);return 1;}
}
