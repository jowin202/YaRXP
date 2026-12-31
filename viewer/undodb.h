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
    //the state before the last change. also_changed: what this change did outside of the map (set_also_changed)
    QJsonObject pop(int map, QJsonObject *also_changed = nullptr);
    //the change that follows the state on top of the stack did more than change the map (a new
    //map size moves positions in the whole project): undo gets this back to take it back too
    void set_also_changed(int map, const QJsonObject &info)
    {
        auto it = this->maps.find(map);
        if (it != this->maps.end() && !it->isEmpty())
            it->last().also_changed = info;
    }
    //an operation that ended where it started: its step is not needed
    void drop_if_top(int map, const QJsonObject &obj)
    {
        auto it = this->maps.find(map);
        if (it != this->maps.end() && it->size() > 1 && it->last().map == obj && it->last().also_changed.isEmpty())
            it->pop();
    }
    //changes all steps of all maps (tile ids after the tileset image was edited, positions after
    //a map got another size). change gets the id of the map and the step
    void transform(const std::function<QJsonObject(int, const QJsonObject&)> &change)
    {
        for (auto it = this->maps.begin(); it != this->maps.end(); ++it)
            for (Step &step : it.value())
                step.map = change(it.key(), step.map);
    }
    void clear() { this->maps.clear(); }
    void clear(int map) { this->maps.remove(map); }

signals:

private:
    struct Step
    {
        QJsonObject map;
        QJsonObject also_changed;
    };
    QHash<int,QStack<Step>> maps;
    static const int max_steps = 100; //per map, every step is a full copy of the map

};

#endif // UNDODB_H
