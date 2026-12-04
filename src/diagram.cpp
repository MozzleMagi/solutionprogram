#include "diagram.h"
#include <algorithm>
#include <map>
#include <pugixml.hpp>
using std::string;
constexpr float W=250,H=80,G=38, PAD=20;
void Diagram::offset(float x,float y){
    for(auto& c:cards){c.rect.x+=x;c.rect.y+=y;}
    for(auto& f:frames){f.rect.x+=x;f.rect.y+=y;}
    for(auto& e:edges){e.x1+=x;e.x2+=x;e.y1+=y;e.y2+=y;}
}
void Diagram::append(Diagram b,float x,float y){
    b.offset(x,y);
    for(auto& c:b.cards)cards.push_back(std::move(c));
    for(auto& f:b.frames)frames.push_back(std::move(f));
    for(auto& e:b.edges)edges.push_back(std::move(e));
    for(auto& w:b.warnings)warnings.push_back(std::move(w));
}
static string title(string s){std::replace(s.begin(),s.end(),'_',' ');return s;}
static const Json& object(const Json& j,const char* key){
    static const Json empty=Json::object();
    if(!j.is_object())return empty;
    auto i=j.find(key);return i!=j.end()&&i->is_object()?*i:empty;
}
static Diagram group(const Json&,const string&,const std::set<string>&,int,const std::set<string>&);
static Diagram action(const string& name,const Json& j,const string& id,const std::set<string>& collapsed,int depth){
    Diagram d;auto type=jsonText(j,"type","Action");
    std::vector<std::pair<string,const Json*>> branches;
    auto collect=[&](const string& label,const Json& branch){auto& a=object(branch,"actions");if(!a.empty()||branch.contains("actions"))branches.emplace_back(label,&a);};
    collect(type=="If"?"True":type=="Foreach"?"For each":type=="Until"?"Until":"Actions",j);
    if(j.is_object()&&j.contains("else"))collect("False",j["else"]);
    for(auto& [key,val]:object(j,"cases").items())collect("Case: "+jsonText(val,"case",key),val);
    if(j.is_object()&&j.contains("default"))collect("Default",j["default"]);
    bool expandable=!branches.empty(),closed=collapsed.contains(id);
    d.width=W;d.height=H;
    d.cards.push_back({{0,0,W,H},id,title(name),type,prettyJson(j),expandable,closed});
    if(!expandable||closed)return d;
    if(depth>=64){d.warnings.push_back("Maximum diagram nesting reached: "+id);return d;}
    // The header, branches and their actions occupy ONE container. External
    // runAfter edges attach to its outer top/bottom, not to the inner actions.
    const bool single=branches.size()==1&&(type=="Scope"||type=="Foreach"||type=="Until"||branches.front().first=="Actions");
    constexpr float header=H, branchHeader=32;
    std::vector<Diagram> children;float total=0,maxH=0;
    for(auto& [label,actions]:branches){
        auto c=group(*actions,id+"/"+label,collapsed,depth+1,{});
        c.width=std::max(c.width,W);c.height=std::max(c.height,32.f);
        total+=c.width+(single?0:2*PAD)+G;maxH=std::max(maxH,c.height);
        children.push_back(std::move(c));
    }
    total-=G;
    d.width=std::max(W,total+2*PAD);
    d.height=header+PAD+maxH+(single?0:branchHeader+2*PAD)+PAD;
    d.frames.push_back({{0,0,d.width,d.height},"",id});
    d.cards.front().rect={0,0,d.width,header};
    d.cards.front().container=true;
    float x=(d.width-total)/2;
    for(size_t i=0;i<children.size();i++){
        auto& c=children[i];float bw=c.width+(single?0:2*PAD);
        float top=header+PAD;
        if(single){
            d.append(std::move(c),x,top);
        }else{
            d.frames.push_back({{x,top,bw,maxH+branchHeader+2*PAD},branches[i].first,id});
            d.edges.push_back({d.width/2,header,x+bw/2,top,""});
            d.append(std::move(c),x+PAD,top+branchHeader+PAD);
        }
        x+=bw+G;
    }
    return d;
}
static Diagram group(const Json& actions,const string& prefix,const std::set<string>& collapsed,int depth,const std::set<string>& triggers){
    Diagram d;if(actions.empty())return d;
    struct Node{string name,id;Diagram block;std::vector<std::pair<string,string>> deps;int rank=0;float x=0,y=0;};
    std::vector<Node> nodes;std::map<string,size_t> indices;
    for(auto& [name,j]:actions.items()){
        Node n;n.name=name;n.id=prefix+"/"+name;n.block=action(name,j,n.id,collapsed,depth);
        for(auto& [dep,status]:object(j,"runAfter").items())n.deps.emplace_back(dep,status.is_array()?status.dump():jsonText(j,"runAfter"));
        if(n.deps.empty()&&!triggers.contains(name))for(auto& t:triggers)n.deps.emplace_back(t,"");
        indices[name]=nodes.size();nodes.push_back(std::move(n));
    }
    // Kahn-style rank assignment: no inferred sequential order and no infinite cycles.
    std::vector<int> indegree(nodes.size());
    std::vector<std::vector<size_t>> next(nodes.size());
    for(size_t i=0;i<nodes.size();i++)for(auto& [dep,status]:nodes[i].deps){
        auto found=indices.find(dep);
        if(found==indices.end()){d.warnings.push_back("Unresolved runAfter: "+dep+" -> "+nodes[i].name);continue;}
        indegree[i]++;next[found->second].push_back(i);
    }
    std::vector<size_t> queue;for(size_t i=0;i<nodes.size();i++)if(!indegree[i])queue.push_back(i);
    for(size_t at=0;at<queue.size();at++)for(auto to:next[queue[at]]){
        nodes[to].rank=std::max(nodes[to].rank,nodes[queue[at]].rank+1);
        if(--indegree[to]==0)queue.push_back(to);
    }
    int maxRank=0;for(auto& n:nodes)maxRank=std::max(maxRank,n.rank);
    if(queue.size()!=nodes.size()){d.warnings.push_back("Cyclic runAfter references; affected actions displayed separately.");for(size_t i=0;i<nodes.size();i++)if(indegree[i])nodes[i].rank=maxRank+1;maxRank++;}
    std::vector<std::vector<size_t>> rows(size_t(maxRank)+1);
    for(size_t i=0;i<nodes.size();i++)rows[size_t(nodes[i].rank)].push_back(i);
    std::vector<float> widths(rows.size()),heights(rows.size());
    for(size_t r=0;r<rows.size();r++){for(auto i:rows[r]){widths[r]+=nodes[i].block.width+G;heights[r]=std::max(heights[r],nodes[i].block.height);}if(!rows[r].empty())widths[r]-=G;d.width=std::max(d.width,widths[r]);}
    float y=0;
    for(size_t r=0;r<rows.size();r++){
        float x=(d.width-widths[r])/2;
        for(auto i:rows[r]){auto& n=nodes[i];n.x=x;n.y=y;x+=n.block.width+G;}
        y+=heights[r]+G+20;
    }
    d.height=std::max(0.f,y-G-20);
    for(auto& n:nodes){
        for(auto& [dep,status]:n.deps){
            auto found=indices.find(dep);if(found==indices.end())continue;auto& from=nodes[found->second];
            d.edges.push_back({from.x+from.block.width/2,from.y+from.block.height,n.x+n.block.width/2,n.y,status});
        }
    }
    for(auto& n:nodes)d.append(std::move(n.block),n.x,n.y);
    return d;
}
Diagram renderFlow(const Json& flow,const std::set<string>& collapsed){
    auto def=definition(flow);if(!def)return {};
    Json combined=Json::object();std::set<string> triggers;
    for(auto& [name,j]:object(*def,"triggers").items()){combined[name]=j;triggers.insert(name);}
    for(auto& [name,j]:object(*def,"actions").items())combined[name]=j;
    auto d=group(combined,"flow",collapsed,0,triggers);
    d.offset(PAD,PAD);d.width+=2*PAD;d.height+=2*PAD;return d;
}
static string nodeValue(pugi::xml_node n,const string& target){
    for(auto a:n.attributes())if(lower(a.name())==target)return a.value();
    for(auto c:n.children())if(lower(c.name())==target)return c.child_value();
    return {};
}
Diagram renderRelationships(const Solution& s,int id){
    Diagram d;auto& table=s.items.at(size_t(id));auto key=lower(table.logical);
    struct Link{string name,other,kind,meta;};std::vector<Link> links;
    std::set<string> seen;
    for(auto& i:s.items)if(i.category=="Relationships"){
        pugi::xml_document doc;if(!doc.load_string(i.metadata.c_str()))continue;auto n=doc.document_element();
        auto a=nodeValue(n,"referencedentityname"),b=nodeValue(n,"referencingentityname");
        if(a.empty())a=nodeValue(n,"entity1name");if(b.empty())b=nodeValue(n,"entity2name");
        if(lower(a)!=key&&lower(b)!=key)continue;
        auto other=lower(a)==key?b:a;
        if(other.empty())other="Not exported";
        if(!seen.insert(i.logical+"|"+other).second)continue;
        links.push_back({i.name,other,lower(a)==key?"Referenced table":"Referencing table",i.metadata});
    }
    d.width=std::max(2*W+3*G,600.f);d.height=std::max(H+2*PAD,float(links.size())*(H+G)+PAD);
    float cy=d.height/2-H/2;
    d.cards.push_back({{PAD,cy,W,H},"table",table.name,table.logical,table.metadata});
    for(size_t i=0;i<links.size();i++){
        auto& l=links[i];float y=PAD+float(i)*(H+G);string type=l.kind;
        bool exported=false;for(auto& item:s.items)if(item.category=="Tables"&&lower(item.logical)==lower(l.other)){exported=true;break;}
        if(!exported)type+=" (not exported)";
        d.cards.push_back({{d.width-W-PAD,y,W,H},"rel/"+std::to_string(i),l.other,type,l.meta});
        d.edges.push_back({PAD+W,cy+H/2,d.width-W-PAD,y+H/2,l.name});
    }
    if(links.empty())d.warnings.push_back("No matching relationship definitions were included in this package.");
    return d;
}
