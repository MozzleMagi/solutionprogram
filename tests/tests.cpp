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
        const char* xml=R"(<ImportExportXml><Entities><Entity><Name>demo</Name><EntityInfo><entity Name="demo"><LocalizedNames><LocalizedName description="Demo table" languagecode="1033"/></LocalizedNames><attributes><attribute PhysicalName="demo_name"><LogicalName>demo_name</LogicalName><displaynames><displayname description="Name" languagecode="1033"/></displaynames></attribute></attributes></entity></EntityInfo></Entity></Entities></ImportExportXml>)";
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
            for(size_t i=0;i<s.items.size();i++){auto& x=s.items[i];if(x.category=="Cloud flows")id=int(i);if(x.category=="Tables")table=int(i);if(x.category=="Columns")column=x.logical=="demo_name";if(x.category=="Missing dependencies")missing=true;}
            check(id>=0&&table>=0&&missing&&column,"component index");check(s.items[table].name=="Demo table","table label");
            auto j=s.flow(id);auto d=renderFlow(j);check(d.cards.size()==6,"all branches");check(d.frames.size()==2,"condition branches");check(d.edges.size()>=4,"runAfter");
            auto folded=renderFlow(j,{"flow/Condition"});check(folded.cards.size()==4,"collapse");
            auto cycle=Json::parse(R"({"actions":{"A":{"runAfter":{"B":["Succeeded"]}},"B":{"runAfter":{"A":["Succeeded"]}}}})");
            check(!renderFlow(cycle).warnings.empty(),"cycle warning");
        }
        std::filesystem::remove(path);std::cout<<"Parser and layout tests passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";std::filesystem::remove(path);return 1;}
}
