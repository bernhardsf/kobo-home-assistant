#pragma once
#include "profile.h"

namespace KoboHA {
// One atomic preference for both native settings and the dashboard.
// The first letter is the battery profile. The last bit enables charge boost.
struct PowerPolicy {
    QString path;
    QByteArray choice;
    explicit PowerPolicy(const QString &file):path(file),choice(preference(file)){
        if(!valid(choice))choice="B1";
    }
    static bool valid(const QByteArray &v){
        return v.size()==2 && QByteArray("PBE").contains(v.at(0)) &&
               (v.at(1)=='0'||v.at(1)=='1');
    }
    bool boost()const{return choice.at(1)=='1';}
    char active(bool charging)const{return charging&&boost()?'P':choice.at(0);}
    bool save(const QByteArray &v){
        if(!valid(v) || !persist(path,v+'\n'))return false;
        choice=v;
        return true;
    }
    enum Pace { Fast, Quiet, Rest };
    Pace pace(bool charging,qint64 ms)const{
        if(active(charging)=='P'||ms<30000)return Fast;
        if(active(charging)=='E'&&ms>=300000)return Rest;
        return Quiet;
    }
};
}
