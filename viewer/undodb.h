#ifndef UNDODB_H
#define UNDODB_H

#include <QObject>
#include <QJsonObject>
#include <QStack>
#include <QHash>
#include <functional>

class UndoDB : public QObject
{
    Q_OBJECT
public:
    explicit UndoDB(QObject *parent = nullptr);
    void push(int map, QJsonObject obj, bool isFirst = false);
    QJsonObject pop(int map);
    //an operation that ended where it started: its step is not needed
    void drop_if_top(int map, const QJsonObject &obj)
    {
        auto it = this->maps.find(map);
        if (it != this->maps.end() && it->size() > 1 && it->last() == obj)
            it->pop();
    }
    //changes all steps of all maps (tile ids after the tileset image was edited)
    void transform(const std::function<QJsonObject(const QJsonObject&)> &change)
    {
        for (QStack<QJsonObject> &stack : this->maps)
            for (QJsonObject &step : stack)
                step = change(step);
    }
    void clear() { this->maps.clear(); }
    void clear(int map) { this->maps.remove(map); }

signals:

private:
    QHash<int,QStack<QJsonObject>> maps;
    static const int max_steps = 100; //per map, every step is a full copy of the map

};

#endif // UNDODB_H
