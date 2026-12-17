#include "../mod/src/native_prompt_draw.h"
#include "../mod/src/spring_prompt.h"
#include <cstdio>
#include <cstdlib>

using native_prompt::Character;
using spring_prompt::header;

static void check(bool ok,const char *name){
    if(!ok){std::fprintf(stderr,"FAIL spring prompt %s\n",name);std::exit(1);}
}
static bool text(const char16_t *s){
    Character chars[96]{};
    int n=0;
    for(;*s;++s){
        check(n<96,"fixture length");
        chars[n++]={uint16_t(*s),1,1.f,{}};
    }
    return header(chars,n);
}

int main(){
    check(text(u"Reflect on\u2026."),"combined suffix");
    check(text(u"REFLECT\u00a0ON ..."),"uppercase with nonbreaking space");
    check(text(u"\u200eReflect\r\non\u200b"),"wrapped heading");
    check(text(u"\uf25bReflect on\uf25c\u2026"),"native font change");
    check(text(u"R\u00c9FLEXION SUR..."),"uppercase accent");
    check(text(u"D\u00fc\u015f\u00fcn..."),"Turkish");
    check(text(u"\u7701\u601d\u2026\u2026"),"double ellipsis");
    check(text(u"\u7701\u601d\u3002"),"ideographic stop");
    check(text(u"\u2067\u062a\u062f\u0628\u0631...\u2069"),"RTL isolate");

    check(!text(u"Reflect on serenity"),"haiku subject");
    check(!text(u"Reflect on\u2026.\nMy father"),"topic in same layout");
    check(!text(u"I must reflect on..."),"dialogue");
    check(!text(u"Reflect on my choices."),"extended sentence");
    check(!text(u"\u7701\u601d\u751f\u547d"),"CJK topic");
    check(!text(u"Reflect...on"),"internal dots");
    check(!text(u"Reflect on?"),"other punctuation");
    check(!text(u"\uf30aReflect on..."),"action token");
    check(!text(u"OnsenChoice1"),"binding is not a question");
    check(!text(u"OnsenChoice2"),"second binding");
    check(!text(u"Reflect") && !text(u"\u2026..."),"fragment");

    Character pair[3]={{0x7701,1,1.f,{}},{0x601d,2,1.f,{}},{0,0xffff,0.f,{}}};
    check(header(pair,2) && header(pair,3),"counted text with or without terminator");
    pair[1].index=0x8002;
    check(!header(pair,2),"button atlas");
    pair[1].index=0xffff;
    check(header(pair,2),"native no-index sentinel");
    check(!header(static_cast<const Character*>(nullptr),2) && !header(pair,-1) &&
          !header(pair,0) && !header(pair,1) && !header(pair,65),"input bounds");
    std::puts("spring prompt checks passed");
}
