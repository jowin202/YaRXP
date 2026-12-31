#include "undodb.h"

UndoDB::UndoDB(QObject *parent)
    : QObject{parent}
{

}

void UndoDB::push(int map, QJsonObject obj, bool isFirst)
{
    if (map < 0) return;
    QStack<Step> &stack = this->maps[map];
    // If the stack is empty, push the object. If the stack is not empty, only push if the new object is different from the last one to prevent duplicates
    if ((isFirst && stack.isEmpty()) || (!isFirst && !stack.isEmpty() && stack.last().map != obj))
    {
        stack.push({obj, QJsonObject()});
        // keep the first element (the state when the map was loaded) and drop the oldest steps after it.
        // Not a step whose change did more than change the map: undo would jump over it and never
        // take that back. Then the first element goes
        while (stack.size() > max_steps)
            stack.removeAt(stack.at(1).also_changed.isEmpty() ? 1 : 0);
    }
}

QJsonObject UndoDB::pop(int map, QJsonObject *also_changed)
{
    if (also_changed != nullptr) *also_changed = QJsonObject();
    auto it = this->maps.find(map);
    if (it == this->maps.end() || it->isEmpty()) return QJsonObject();
    if (also_changed != nullptr) *also_changed = it->last().also_changed;
    // If there is only one element, return it without popping to prevent emptying the stack
    if (it->size() == 1)
    {
        it->first().also_changed = QJsonObject(); //it is taken back only once
        return it->first().map;
    }
    return it->pop().map;
}
