#include "system.h"

#include <cstdio>
#include <string>

static void *smoke_task(void *arg)
{
    int *value = static_cast<int*>(arg);
    if (value != nullptr) {
        *value += 1;
    }
    return nullptr;
}

int main(void)
{
    std::printf("time=%s\n", os::Time::format().c_str());
    std::printf("cpus=%d/%d\n", os::SystemInfo::get_nprocs(), os::SystemInfo::get_nprocs_conf());
    std::printf("current_exe=%s\n", os::Directory::get_cur_executable_path().c_str());

    os::Mutex mutex;
    if (mutex.lock() != 0 || mutex.unlock() != 0) {
        std::printf("mutex failed\n");
        return 1;
    }

    int task_value = 0;
    {
        os::ThreadPool pool;
        os::Task task;
        task.thread_arg = &task_value;
        task.work_func = smoke_task;
        pool.add_task(task);
        os::Time::sleep(100);
    }
    std::printf("task_value=%d\n", task_value);

    const std::string file_path = "mingw_smoke.txt";
    {
        os::File file;
        if (file.open(file_path, O_RDWR | O_CREAT | O_TRUNC, 0644) != 0) {
            std::printf("file open failed\n");
            return 1;
        }
        basic::ByteBuffer buffer(std::string("hello"));
        if (file.write(buffer, 5) != 5) {
            std::printf("file write failed\n");
            return 1;
        }
    }

    const std::string dir_path = "mingw_smoke_dir";
    {
        os::Directory dir;
        if (dir.create(dir_path, os::EFileType_Dir, true, DEFAULT_DIR_RIGHT) != 0) {
            std::printf("dir create failed\n");
            return 1;
        }
        if (dir.open_dir(dir_path) != 0) {
            std::printf("dir open failed\n");
            return 1;
        }
        std::printf("dir entries=%zu\n", dir.file_list().size());
    }

    {
        os::Directory dir;
        if (dir.remove(dir_path, true) != 0) {
            std::printf("dir remove failed\n");
            return 1;
        }
    }
    std::remove(file_path.c_str());

    {
        os::SocketTCP socket;
        if (socket.create_socket("127.0.0.1", 0) != 0) {
            std::printf("socket create failed\n");
            return 1;
        }
        std::printf("socket_handle=%lld\n", static_cast<long long>(socket.get_socket()));
        socket.close();
    }

    const os::mtime_t parsed = os::Time::convert_to("2026-01-02 03:04:05", true);
    std::printf("parsed=%llu text=%s\n", static_cast<unsigned long long>(parsed),
                os::Time::convert_to(parsed, true).c_str());

    std::printf("mingw smoke ok\n");
    return 0;
}
