#include "enemy_log.h"
#include <cassert>
#include <cstring>
#include <cstdio>
int main(){
    enemy_log::Entry a,b;
    char text[168]{};
    assert(!a.format(101,1,text,sizeof text));
    a.reset(101,2,14,0xf1);
    b.reset(102,2,14,0xf1);
    a.note(101,654,65);
    a.noteReaction(101,0xbda9c8b24df952cfull);
    a.note(101,654,0);
    assert(a.format(101,1,text,sizeof text));
    puts(text);
    assert(strstr(text,"E002.2")&&strstr(text,"65 cm")&&strstr(text,"guard=spear"));
    assert(b.format(102,2,text,sizeof text)&&strstr(text,"E003.2")&&!strstr(text,"spear"));
    a.reset(201,3,14,0xba);
    a.note(101,654,64);
    a.noteReaction(101,0xbda9c8b24df952cfull);
    assert(!a.format(101,1,text,sizeof text));
    assert(a.format(201,1,text,sizeof text)&&strstr(text,"E002.3")&&!strstr(text,"spear"));
    puts(text);
    a.noteReaction(201,0xd9645abf38e7ef61ull);
    assert(a.format(201,1,text,sizeof text)&&strstr(text,"guard=shield"));
    puts("PASS distinct same-type enemies, guard family and reused slots");
}
