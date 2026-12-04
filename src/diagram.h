#pragma once
#include "model.h"
#include <set>
struct Rect { float x,y,w,h; };
struct Card { Rect rect; std::string id,name,type,metadata; bool expandable=false,collapsed=false,container=false; };
// An empty title denotes the outer container of an expanded action.
struct Frame { Rect rect; std::string title; std::string owner; };
struct Edge { float x1,y1,x2,y2; std::string label; };
struct Diagram {
    float width=0,height=0;
    std::vector<Card> cards;
    std::vector<Frame> frames;
    std::vector<Edge> edges;
    std::vector<std::string> warnings;
    void offset(float x,float y);
    void append(Diagram other,float x,float y);
};
Diagram renderFlow(const Json& flow,const std::set<std::string>& collapsed={});
Diagram renderRelationships(const Solution& solution,int table);
