#include "model.h"
#include <pugixml.hpp>
#include <algorithm>
#include <sstream>
#include <stdexcept>
#include <cctype>
#include <cstdio>

using std::string;
using pugi::xml_node;
string lower(string s) { for(auto& c:s) c=char(std::tolower((unsigned char)c)); return s; }
static string normalized(string s) { std::replace(s.begin(),s.end(),'\\','/'); while(s.starts_with('/')) s.erase(0,1); return lower(s); }
Archive::Archive(const std::filesystem::path& path) {
#ifdef _WIN32
    stream = _wfopen(path.c_str(), L"rb");
#else
    stream = fopen(path.c_str(), "rb");
#endif
    if(!stream) throw std::runtime_error("Cannot open file.");
    if(!mz_zip_reader_init_cfile(&zip,stream,0,0)) { fclose(stream); stream=nullptr; throw std::runtime_error("Invalid or unsupported ZIP archive."); }
    try {
        auto count=mz_zip_reader_get_num_files(&zip);
        if(count>500000) throw std::runtime_error("Archive contains too many entries.");
        entries.reserve(count);
        for(unsigned i=0;i<count;i++){
            mz_zip_archive_file_stat st{};
            if(!mz_zip_reader_file_stat(&zip,i,&st)||st.m_is_directory) continue;
            auto n=mz_zip_reader_get_filename(&zip,i,nullptr,0);
            if(!n) continue;
            string path(n,'\0'); mz_zip_reader_get_filename(&zip,i,path.data(),n); path.resize(n-1);
            entries.push_back({std::move(path),st.m_uncomp_size,i});
        }
    } catch (...) { mz_zip_reader_end(&zip); fclose(stream); stream=nullptr; throw; }
}
Archive::~Archive(){ if(stream){mz_zip_reader_end(&zip); fclose(stream);} }
int Archive::find(string path) const {
    path=normalized(std::move(path));
    for(size_t i=0;i<entries.size();i++) if(normalized(entries[i].path)==path) return int(i);
    return -1;
}
string Archive::read(int i,uint64_t max) {
    const auto& e=entries.at(size_t(i));
    if(e.size>max) throw std::runtime_error("Entry exceeds the local preview size limit.");
    string data(size_t(e.size),'\0');
    if(e.size && !mz_zip_reader_extract_to_mem(&zip,e.index,data.data(),data.size(),0))
        throw std::runtime_error("Cannot decompress entry (corrupt or encrypted).");
    return data;
}
string jsonText(const Json& j,const string& k,const string& fallback){
    if(!j.is_object()) return fallback;
    auto i=j.find(k); if(i==j.end()||i->is_null()) return fallback;
    return i->is_string()?i->get<string>():i->dump();
}
string prettyJson(const Json& j){return j.dump(2,' ',false,Json::error_handler_t::replace);}
const Json* definition(const Json& j){
    if(!j.is_object()) return nullptr;
    if(j.contains("triggers")||j.contains("actions")) return &j;
    for(const auto* key:{"definition","properties","workflowDefinition","workflow"}) {
        auto i=j.find(key); if(i!=j.end()) if(auto d=definition(*i)) return d;
    }
    return nullptr;
}
static string tag(xml_node n){string s=n.name(); auto p=s.find(':'); return lower(p==string::npos?s:s.substr(p+1));}
static xml_node child(xml_node n,const string& name){for(auto c:n.children())if(tag(c)==name)return c;return {};}
static string value(xml_node n,const string& name){
    for(auto a:n.attributes()) if(lower(a.name())==name) return a.value();
    return child(n,name).child_value();
}
static string first(xml_node n,std::initializer_list<const char*> names){for(auto k:names){auto s=value(n,k);if(!s.empty())return s;}return {};}
static string label(xml_node n){
    for(const char* k:{"displaynames","localizednames","names","labels","descriptions"}){
        auto group=child(n,k);
        string fallback;
        for(auto l:group.children()){
            auto s=first(l,{"description","name","label","value"});if(s.empty())s=l.child_value();
            if(s.empty())continue;
            if(first(l,{"languagecode","language"})=="1033")return s;
            if(fallback.empty())fallback=s;
        }
        if(!fallback.empty())return fallback;
    }
    return first(n,{"displayname","name","uniquename"});
}
static string xmlText(xml_node n){std::ostringstream s;n.print(s,"  ");return s.str();}
static pugi::xml_document parse(const string& s){
    pugi::xml_document d;auto r=d.load_buffer(s.data(),s.size(),pugi::parse_default);
    if(!r)throw std::runtime_error(r.description());return d;
}
int Solution::add(Item i){items.push_back(std::move(i));return int(items.size()-1);}
void Solution::parseManifest(const string& s){
    auto d=parse(s); auto m=child(d.document_element(),"solutionmanifest");
    if(!m)m=d.document_element();
    name=first(m,{"localizedname","uniquename"});auto l=label(m);if(!l.empty())name=l;
    version=value(m,"version");managed=value(m,"managed");
    for(auto n:child(m,"rootcomponents").children()){
        string logical=first(n,{"schemaname","id"});auto type=value(n,"type");
        add({logical,logical,"Root components",xmlText(n)});
        if(!type.empty())items.back().name="Type "+type+" | "+logical;
    }
    for(auto n:child(m,"missingdependencies").children()){
        auto required=child(n,"required");auto dep=child(n,"dependent");
        auto a=first(required,{"displayname","schemaname","id"}),b=first(dep,{"displayname","schemaname","id"});
        add({a.empty()?"Unresolved component":a,b,"Missing dependencies",xmlText(n)});
    }
    add({name.empty()?"Solution manifest":name,version,"Overview",xmlText(m)});
}
static string componentCategory(const string& t){
    static const std::unordered_map<string,string> cats={
        {"workflow","Processes"},{"entityrelationship","Relationships"},{"relationship","Relationships"},
        {"optionset","Choices"},{"role","Security roles"},{"webresource","Web resources"},
        {"pluginassembly","Plug-ins"},{"plugintype","Plug-in types"},{"sdkmessageprocessingstep","Steps"},{"sdkmessageprocessingstepimage","Images"},
        {"appmodule","Model-driven apps"},{"canvasapp","Canvas apps"},{"sitemap","Site maps"},
        {"connectionreference","Connection references"},{"environmentvariabledefinition","Environment variables"},
        {"environmentvariablevalue","Values"},{"customcontrol","Controls"},
        {"dashboard","Dashboards"},{"systemform","Forms"},{"savedquery","Views"},
        {"report","Reports"},{"fieldsecurityprofile","Security profiles"},{"customapi","Custom APIs"},
        {"customapirequestparameter","Request parameters"},{"customapiresponseproperty","Response properties"},{"option","Options"},{"attribute","Columns"},{"entitykey","Keys"},{"savedqueryvisualization","Charts"},{"visualization","Charts"},{"appmodulecomponent","App components"},{"roleprivilege","Privileges"},{"fieldpermission","Field permissions"}};
    auto i=cats.find(t);return i==cats.end()?"Other components":i->second;
}

static string componentLogical(xml_node n){
    return first(n,{"logicalname","uniquename","schemaname","name","physicalname","id","workflowid","pluginassemblyid","plugintypeid","sdkmessageprocessingstepid","sdkmessageprocessingstepimageid","environmentvariabledefinitionid","environmentvariablevalueid","customapiid","customapirequestparameterid","customapiresponsepropertyid","savedqueryid","formid","entityrelationshipid","value"});
}
// Recognise exported child elements only under their corresponding component.
static string nestedCategory(const string& owner,const string& t,const string& container){
    if(owner=="Tables"){
        if(t=="attribute"&&container=="attributes")return "Columns";
        if(t=="savedquery")return "Views";
        if(t=="systemform")return "Forms";
        if(t=="entityrelationship")return "Relationships";
        if(t=="visualization"||t=="savedqueryvisualization")return "Charts";
        if(t=="entitykey")return "Keys";
    }
    if(owner=="Plug-ins"&&t=="plugintype")return "Plug-in types";
    if((owner=="Plug-ins"||owner=="Plug-in types")&&t=="sdkmessageprocessingstep")return "Steps";
    if(owner=="Steps"&&t=="sdkmessageprocessingstepimage")return "Images";
    if(owner=="Environment variables"&&t=="environmentvariablevalue")return "Values";
    if(owner=="Custom APIs"&&t=="customapirequestparameter")return "Request parameters";
    if(owner=="Custom APIs"&&t=="customapiresponseproperty")return "Response properties";
    if((owner=="Columns"||owner=="Choices")&&t=="option"&&container=="options")return "Options";
    if(owner=="Model-driven apps"&&t=="appmodulecomponent")return "App components";
    if(owner=="Security roles"&&t=="roleprivilege")return "Privileges";
    if(owner=="Security profiles"&&t=="fieldpermission")return "Field permissions";
    return {};
}
static void indexChildren(Solution& s,xml_node node,int owner,int depth=0){
    if(depth>80)return;
    for(auto c:node.children()){
        if(c.type()!=pugi::node_element)continue;
        auto cat=nestedCategory(s.items[size_t(owner)].category,tag(c),tag(node));
        if(cat.empty()){indexChildren(s,c,owner,depth+1);continue;}
        auto logical=componentLogical(c),name=label(c);
        int id=s.add({name.empty()?(logical.empty()?string(c.name()):logical):name,logical,cat,xmlText(c),owner});
        indexChildren(s,c,id,depth+1);
    }
}

void Solution::parseCustomizations(const string& s){
    auto d=parse(s);auto root=d.document_element();
    for(auto outer:child(root,"entities").children()){
        if(tag(outer)!="entity")continue;
        auto entity=child(child(outer,"entityinfo"),"entity");if(!entity)entity=outer;
        auto logical=first(entity,{"name","logicalname","schemaname"});
        if(logical.empty())logical=first(outer,{"name","logicalname"});
        auto display=label(entity);if(display.empty())display=label(child(outer,"name"));
        if(display.empty())display=logical;
        // Table-level metadata excludes large child collections; the full XML is available in Files.
        pugi::xml_document summary;auto copy=summary.append_copy(entity);
        for(auto c=copy.first_child();c;){auto next=c.next_sibling();auto t=tag(c);if(t=="attributes"||t=="savedqueries"||t=="formxml")copy.remove_child(c);c=next;}
        int parent=add({display,logical,"Tables",xmlText(copy)});
        indexChildren(*this,outer,parent);
    }
    for(auto group:root.children()){
        auto g=tag(group);if(g=="entities"||g=="solutionmanifest")continue;
        for(auto n:group.children()){
            if(n.type()!=pugi::node_element)continue;
            auto t=tag(n);auto cat=componentCategory(t);
            auto logical=componentLogical(n);
            auto display=label(n);if(display.empty())display=logical;
            int file=-1;
            if(t=="workflow"&&value(n,"category")=="2")cat="Business rules";
            if(archive && t=="workflow"){
                auto path=first(n,{"jsonfilename","xamlfilename"});
                if(!path.empty())file=archive->find(path);
                if(file<0&&!path.empty())file=archive->find("Workflows/"+path);
                if(file>=0&&lower(archive->entries[size_t(file)].path).ends_with(".json"))cat="Cloud flows";
            }
            int id=add({display.empty()?t:display,logical,cat,xmlText(n),-1,file});
            indexChildren(*this,n,id);
        }
    }
}

static string identity(string s){
    s=lower(std::move(s));
    auto begin=s.find_first_not_of(" \t\r\n{"),end=s.find_last_not_of(" \t\r\n}");
    return begin==string::npos?string():s.substr(begin,end-begin+1);
}
static string reference(xml_node n,const string& key){
    auto c=child(n,key);
    if(c){
        auto v=first(c,{"id","uniquename","logicalname","schemaname","name"});
        if(!v.empty())return v;
    }
    return value(n,key);
}
void Solution::linkOwners(){
    // Resolve only explicit exported identities. Ambiguous or missing owners remain unassigned.
    std::unordered_map<string,int> ids;
    auto remember=[&](const string& category,const string& key,int id){
        auto k=identity(key);if(k.empty())return;
        auto [it,added]=ids.emplace(category+"|"+k,id);if(!added&&it->second!=id)it->second=-1;
    };
    const std::unordered_map<string,std::vector<string>> ownerKeys={
        {"Tables",{"name","logicalname","schemaname","entityid"}},
        {"Plug-ins",{"pluginassemblyid","assemblyid","name"}},
        {"Plug-in types",{"plugintypeid","typename","name"}},
        {"Steps",{"sdkmessageprocessingstepid"}},
        {"Environment variables",{"environmentvariabledefinitionid","schemaname"}},
        {"Custom APIs",{"customapiid","uniquename"}}
    };
    for(size_t i=0;i<items.size();i++){
        auto& item=items[i];auto keys=ownerKeys.find(item.category);if(keys==ownerKeys.end())continue;
        remember(item.category,item.logical,int(i));
        pugi::xml_document d;if(!d.load_string(item.metadata.c_str()))continue;
        auto n=d.document_element();
        for(auto& k:keys->second)remember(item.category,reference(n,k),int(i));
    }
    auto resolve=[&](const string& cat,const string& key){
        auto it=ids.find(cat+"|"+identity(key));return it==ids.end()?-1:it->second;
    };
    const std::unordered_map<string,std::pair<string,std::vector<string>>> rules={
        {"Columns",{"Tables",{"entitylogicalname","entityname","entityid"}}},
        {"Forms",{"Tables",{"objecttypecode","entityname","entitylogicalname"}}},
        {"Views",{"Tables",{"returnedtypecode","entityname","entitylogicalname"}}},
        {"Charts",{"Tables",{"primaryentitytypecode","entityname","entitylogicalname"}}},
        {"Keys",{"Tables",{"entityname","entitylogicalname","entityid"}}},
        {"Business rules",{"Tables",{"primaryentity","primaryentityname"}}},
        {"Plug-in types",{"Plug-ins",{"pluginassemblyid","assemblyid"}}},
        {"Steps",{"Plug-in types",{"plugintypeid","eventhandler","eventhandlerid"}}},
        {"Images",{"Steps",{"sdkmessageprocessingstepid"}}},
        {"Values",{"Environment variables",{"environmentvariabledefinitionid"}}},
        {"Request parameters",{"Custom APIs",{"customapiid"}}},
        {"Response properties",{"Custom APIs",{"customapiid"}}}
    };
    for(size_t i=0;i<items.size();i++){
        auto& item=items[i];
        auto rule=rules.find(item.category);
        if(item.category!="Relationships"&&(item.parent>=0||rule==rules.end()))continue;
        pugi::xml_document d;if(!d.load_string(item.metadata.c_str()))continue;auto n=d.document_element();
        if(item.category=="Relationships"){
            for(auto key:{"referencedentityname","referencingentityname","entity1name","entity2name"}){
                int id=resolve("Tables",reference(n,key));if(id<0)continue;
                if(item.parent<0)item.parent=id;
                else if(item.parent!=id&&std::find(item.relatedParents.begin(),item.relatedParents.end(),id)==item.relatedParents.end())item.relatedParents.push_back(id);
            }
        }else{
            for(auto& key:rule->second.second){
                int id=resolve(rule->second.first,reference(n,key));if(id>=0&&id!=int(i)){item.parent=id;break;}
            }
        }
    }
}
bool Solution::inScope(int id,int owner) const{
    const auto& i=items.at(size_t(id));
    return i.parent==owner||(owner>=0&&std::find(i.relatedParents.begin(),i.relatedParents.end(),owner)!=i.relatedParents.end());
}
bool Solution::hasChildren(int owner) const{
    for(size_t i=0;i<items.size();i++)if(inScope(int(i),owner))return true;
    return false;
}
std::vector<string> Solution::childCategories(int owner) const{
    std::vector<string> result;
    for(size_t i=0;i<items.size();i++)if(inScope(int(i),owner)){
        const auto& cat=items[i].category;
        if(std::find(result.begin(),result.end(),cat)==result.end())result.push_back(cat);
    }
    return result;
}

void Solution::indexFiles(){
    for(size_t i=0;i<archive->entries.size();i++){
        const auto& e=archive->entries[i];auto p=normalized(e.path);
        auto name=e.path.substr(e.path.find_last_of("/\\")+1);
        add({name,e.path,"Files",std::to_string(e.size)+" bytes",-1,int(i)});
        if((p.starts_with("workflows/")||p.starts_with("modernflows/"))&&p.ends_with(".json")){
            bool exists=false;for(auto& item:items)if(item.category=="Cloud flows"&&item.file==int(i)){exists=true;break;}
            if(!exists)add({name.substr(0,name.size()-5),e.path,"Cloud flows","Exported workflow JSON",-1,int(i)});
        }
    }
}
Solution::Solution(const std::filesystem::path& path):archive(std::make_unique<Archive>(path)){
    auto u8=path.filename().u8string();name.assign(u8.begin(),u8.end());
    for(auto f:{"solution.xml","customizations.xml"}){
        auto i=archive->find(f);if(i<0){warnings.push_back(string(f)+" is not present.");continue;}
        try{auto s=archive->read(i,256ull*1024*1024);if(string(f)=="solution.xml")parseManifest(s);else parseCustomizations(s);}
        catch(const std::exception& e){warnings.push_back(string(f)+": "+e.what());}
    }
    linkOwners();
    indexFiles();
}
string Solution::details(int id){
    auto& i=items.at(size_t(id));string s=i.metadata;
    if(i.file>=0){
        const auto& e=archive->entries.at(size_t(i.file));auto p=lower(e.path);
        s+="\n\nArchive entry: "+e.path+"\n";
        if(p.ends_with(".xml")||p.ends_with(".json")||p.ends_with(".txt")||p.ends_with(".js")||p.ends_with(".html")||p.ends_with(".css")||p.ends_with(".xaml")||p.ends_with(".yml")||p.ends_with(".yaml")||p.ends_with(".csv")){
            try{
                auto raw=archive->read(i.file,16ull*1024*1024);
                if(p.ends_with(".json")){auto j=Json::parse(raw,nullptr,false);if(!j.is_discarded())raw=prettyJson(j);}
                s+=raw;
            }catch(const std::exception& e){s+=e.what();}
        }else s+="Binary entry; not executed or decoded.";
    }
    return s;
}
Json Solution::flow(int id){
    auto& i=items.at(size_t(id));if(i.file<0)throw std::runtime_error("Flow definition is not included in this solution.");
    auto j=Json::parse(archive->read(i.file));if(!definition(j))throw std::runtime_error("No supported workflow definition found. Raw metadata remains available.");
    return j;
}
