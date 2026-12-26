#pragma once
#include <winsock2.h>
#include <windows.h>
#include <string>
#include <vector>
struct Task { int id; bool done; std::wstring title, tag, due; };
// Sends one command to Java. On success fills 'tasks' and returns true.
bool bridgeSend(const std::wstring& command, std::vector<Task>& tasks);
void createPill(HINSTANCE inst);
extern bool hoverPaused;
void setOpacity(int percent);
int getOpacity();
