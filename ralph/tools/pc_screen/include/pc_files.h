// open(), read(), write() on the pretend SD card's files.
#pragma once
#include <SD.h>
enum { O_RDONLY = 0, O_WRONLY = 1, O_RDWR = 2, O_CREAT = 64, O_TRUNC = 512, O_APPEND = 1024 }; typedef long off_t; struct stat { off_t st_size; };
struct PcOpenFile { std::shared_ptr<std::string> data; size_t at = 0; }; inline std::vector<PcOpenFile> pcOpenFiles;
inline int open(const char* path, int flags, int = 0) { const char* p = strncmp(path, "/sd", 3) ? path : path + 3; if (!pcCard.inserted) return -1; auto f = pcCard.files.find(p); if (f == pcCard.files.end()) { if (!(flags & O_CREAT)) return -1; pcCard.files[p] = std::make_shared<std::string>(); } PcOpenFile file{ pcCard.files[p] }; if (flags & O_TRUNC) file.data->clear(); if (flags & O_APPEND) file.at = file.data->size(); pcOpenFiles.push_back(file); return (int)pcOpenFiles.size() + 2; }
inline ssize_t write(int f, const void* b, size_t n) { auto& o = pcOpenFiles[f - 3]; size_t grows = o.at + n > o.data->size() ? o.at + n - o.data->size() : 0; if (!pcCard.inserted) return -1; n -= grows - min(grows, pcCard.room()); if (!n) return 0; if (o.data->size() < o.at + n) o.data->resize(o.at + n); memcpy(&(*o.data)[o.at], b, n); o.at += n; return n; }
inline ssize_t read(int f, void* b, size_t n) { auto& o = pcOpenFiles[f - 3]; n = min(n, o.data->size() - min(o.at, o.data->size())); memcpy(b, o.data->data() + o.at, n); o.at += n; return n; }
inline off_t lseek(int f, off_t to, int from) { auto& o = pcOpenFiles[f - 3]; long base = from == SEEK_SET ? 0 : from == SEEK_CUR ? (long)o.at : (long)o.data->size(); if (base + to < 0) return -1; return (off_t)(o.at = base + to); }
inline int ftruncate(int f, off_t n) { pcOpenFiles[f - 3].data->resize(n); return 0; } inline int fstat(int f, struct stat* s) { s->st_size = (off_t)pcOpenFiles[f - 3].data->size(); return 0; } inline int fsync(int) { return 0; } inline int close(int f) { pcOpenFiles[f - 3].data = std::make_shared<std::string>(); return 0; }
