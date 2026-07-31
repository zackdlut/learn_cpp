// C++17 std::filesystem 配套示例
// 编译：g++ -std=c++17 -Wall -Wextra docs/cpp17/cpp17_filesystem_demo.cpp -o /tmp/cpp17_filesystem_demo
// 运行：/tmp/cpp17_filesystem_demo
//
// 示例会在系统临时目录下建一个沙盒目录，所有增删改都发生在沙盒内，结束时自动清理。
// GCC 8 及更早版本还需要额外链接 -lstdc++fs。

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace
{

void title(const char* text)
{
    std::cout << "\n--- " << text << " ---\n";
}

// 造一个内容长度可控的文件
void write_file(const fs::path& p, const std::string& content)
{
    fs::create_directories(p.parent_path());
    std::ofstream out{p};
    out << content;
}

}  // namespace

// ===========================================================================
// 1. path：纯字符串解析，不碰磁盘
// ===========================================================================
namespace demo1_path
{

void run()
{
    title("1. path 路径解析（不访问磁盘）");

    const fs::path p = "/home/user/docs/report.tar.gz";

    std::cout << "  完整路径      : " << p << '\n';
    std::cout << "  root_name()   : " << p.root_name() << "   (Windows 下是 \"C:\" 之类)\n";
    std::cout << "  root_directory: " << p.root_directory() << '\n';
    std::cout << "  parent_path() : " << p.parent_path() << '\n';
    std::cout << "  filename()    : " << p.filename() << '\n';
    std::cout << "  stem()        : " << p.stem() << "   (只去掉最后一个扩展名)\n";
    std::cout << "  extension()   : " << p.extension() << '\n';
    std::cout << "  is_absolute() : " << std::boolalpha << p.is_absolute() << std::noboolalpha
              << '\n';

    // 拼接：用 / 运算符，自动处理分隔符
    const fs::path full = fs::path{"/var/log"} / "app" / "error.log";
    std::cout << "  拼接 \"/var/log\" / \"app\" / \"error.log\" = " << full << '\n';
    std::cout << "    比手工拼字符串安全：不用操心要不要补分隔符，也自动适配 Windows 的 \\\n";

    // 就地替换
    fs::path cfg = "settings.json";
    cfg.replace_extension(".bak");
    std::cout << "  replace_extension(\".bak\") -> " << cfg << '\n';

    // 规范化：消除 . 和 ..，不访问磁盘
    const fs::path messy = "/usr/local/../bin/./tool";
    std::cout << "  lexically_normal(\"/usr/local/../bin/./tool\") = " << messy.lexically_normal()
              << "   (纯字符串运算，不查磁盘)\n";

    // 相对路径计算
    std::cout << "  lexically_relative: " << fs::path{"/a/b/c/d"}.lexically_relative("/a/b")
              << '\n';

    // path 本身可迭代，逐段遍历
    std::cout << "  逐段遍历 \"/usr/local/bin\": ";
    for (const auto& part : fs::path{"/usr/local/bin"})
    {
        std::cout << '[' << part.string() << ']';
    }
    std::cout << '\n';

    std::cout << "  关键点：path 只是路径字符串的封装，构造成功不代表文件真的存在\n";
    const fs::path ghost = "/definitely/not/here.txt";
    std::cout << "    fs::path{\"" << ghost.string() << "\"} 构造成功，但 exists() = "
              << std::boolalpha << fs::exists(ghost) << std::noboolalpha << '\n';
}

}  // namespace demo1_path

// ===========================================================================
// 2. 建沙盒 + 状态查询
// ===========================================================================
namespace demo2_status
{

fs::path make_sandbox()
{
    const fs::path root = fs::temp_directory_path() / "cpp17_fs_demo";
    fs::remove_all(root);   // 防止上次运行留下的残余

    write_file(root / "readme.md", "# 示例沙盒\n");
    write_file(root / "src" / "main.cpp", std::string(1200, 'a'));
    write_file(root / "src" / "util.cpp", std::string(800, 'b'));
    write_file(root / "src" / "util.hpp", std::string(300, 'c'));
    write_file(root / "docs" / "guide.md", std::string(500, 'd'));
    write_file(root / "docs" / "images" / "logo.png", std::string(2048, 'e'));
    write_file(root / "build" / "app.o", std::string(4096, 'f'));
    fs::create_directories(root / "empty_dir");
    fs::create_directories(root / "docs" / "drafts");

    return root;
}

void run(const fs::path& root)
{
    title("2. 状态查询（会访问磁盘）");

    std::cout << "  沙盒目录: " << root << '\n';

    const fs::path file = root / "src" / "main.cpp";
    std::cout << "  exists(src/main.cpp)          = " << std::boolalpha << fs::exists(file)
              << '\n';
    std::cout << "  is_regular_file(src/main.cpp) = " << fs::is_regular_file(file) << '\n';
    std::cout << "  is_directory(src)             = " << fs::is_directory(root / "src") << '\n';
    std::cout << "  is_empty(empty_dir)           = " << fs::is_empty(root / "empty_dir") << '\n';
    std::cout << "  is_symlink(src/main.cpp)      = " << fs::is_symlink(file) << std::noboolalpha
              << '\n';
    std::cout << "  file_size(src/main.cpp)       = " << fs::file_size(file) << " 字节\n";
    std::cout << "  注意 file_size 只对普通文件有意义，对目录调用行为未定义，"
                 "先判断 is_regular_file\n";

    // 符号链接：status 跟随链接，symlink_status 看链接本身
    std::error_code ec;
    const fs::path  link = root / "link_to_main";
    fs::create_symlink(file, link, ec);
    if (!ec)
    {
        std::cout << "  创建符号链接 link_to_main -> src/main.cpp\n";
        std::cout << "    fs::status(link).type() 跟随链接        -> 普通文件? "
                  << std::boolalpha << (fs::status(link).type() == fs::file_type::regular) << '\n';
        std::cout << "    fs::symlink_status(link).type() 看链接本身 -> 符号链接? "
                  << (fs::symlink_status(link).type() == fs::file_type::symlink) << std::noboolalpha
                  << '\n';
        std::cout << "    is_symlink / is_regular_file 这类函数默认走 status（跟随链接），"
                     "这是常见误解点\n";
    }

    // 权限
    const fs::perms perms = fs::status(file).permissions();
    std::cout << "  权限位: ";
    const auto show = [perms](fs::perms bit, char letter) {
        std::cout << ((perms & bit) != fs::perms::none ? letter : '-');
    };
    show(fs::perms::owner_read, 'r');
    show(fs::perms::owner_write, 'w');
    show(fs::perms::owner_exec, 'x');
    show(fs::perms::group_read, 'r');
    show(fs::perms::group_write, 'w');
    show(fs::perms::group_exec, 'x');
    show(fs::perms::others_read, 'r');
    show(fs::perms::others_write, 'w');
    show(fs::perms::others_exec, 'x');
    std::cout << '\n';

    // 磁盘空间
    const fs::space_info si = fs::space(root);
    std::cout << "  磁盘空间: 容量 " << si.capacity / (1024 * 1024 * 1024) << " GB , 可用 "
              << si.available / (1024 * 1024 * 1024) << " GB\n";
}

}  // namespace demo2_status

// ===========================================================================
// 3. 目录遍历
// ===========================================================================
namespace demo3_iterate
{

void run(const fs::path& root)
{
    title("3. 目录遍历");

    // 单层遍历
    std::cout << "  单层遍历 directory_iterator（结果顺序由文件系统决定，这里排序后输出）：\n";
    std::vector<fs::directory_entry> entries;
    for (const auto& entry : fs::directory_iterator{root})
    {
        entries.push_back(entry);
    }
    std::sort(entries.begin(), entries.end(),
              [](const auto& a, const auto& b) { return a.path() < b.path(); });
    for (const auto& entry : entries)
    {
        std::cout << "    " << std::left << std::setw(16) << entry.path().filename().string()
                  << std::right;
        if (entry.is_directory())
        {
            std::cout << "  [目录]";
        }
        else if (entry.is_symlink())
        {
            std::cout << "  [符号链接]";
        }
        else if (entry.is_regular_file())
        {
            std::cout << "  [" << entry.file_size() << " 字节]";
        }
        std::cout << '\n';
    }
    std::cout << "    directory_entry 缓存了状态，用 entry.is_directory() / entry.file_size()\n";
    std::cout << "    比拿 path 再调自由函数少一次系统调用\n";

    // 递归遍历 + depth() 缩进
    std::cout << "  递归遍历 recursive_directory_iterator（depth() 做缩进）：\n";
    std::vector<std::pair<int, fs::path>> tree;
    for (auto it = fs::recursive_directory_iterator{root};
         it != fs::recursive_directory_iterator{}; ++it)
    {
        tree.emplace_back(it.depth(), it->path());
    }
    std::sort(tree.begin(), tree.end(),
              [](const auto& a, const auto& b) { return a.second < b.second; });
    for (const auto& [depth, path] : tree)
    {
        std::cout << "    " << std::string(static_cast<std::size_t>(depth) * 2, ' ')
                  << path.filename().string() << '\n';
    }
    std::cout << "    注意 depth() 是迭代器的成员而不是 directory_entry 的，"
                 "要用它就不能写 range-based for\n";

    // 跳过某个目录：disable_recursion_pending
    std::cout << "  用 disable_recursion_pending() 跳过 build 目录（不进去看）：\n";
    std::vector<std::string> visited;
    for (auto it = fs::recursive_directory_iterator{root};
         it != fs::recursive_directory_iterator{}; ++it)
    {
        if (it->is_directory() && it->path().filename() == "build")
        {
            it.disable_recursion_pending();   // 本层记下它，但不下钻
            continue;
        }
        if (it->is_regular_file())
        {
            visited.push_back(it->path().filename().string());
        }
    }
    std::sort(visited.begin(), visited.end());
    std::cout << "    遍历到的文件: ";
    for (const auto& name : visited)
    {
        std::cout << name << ' ';
    }
    std::cout << "\n    (app.o 不在里面，说明 build 目录确实被跳过了)\n";
    std::cout << "    实战里常用它跳过 .git / node_modules / build 这类目录\n";
}

}  // namespace demo3_iterate

// ===========================================================================
// 4. 文件与目录操作
// ===========================================================================
namespace demo4_operations
{

void run(const fs::path& root)
{
    title("4. 文件与目录操作");

    const fs::path work = root / "work";

    fs::create_directories(work / "output" / "logs");
    std::cout << "  create_directories(work/output/logs) 相当于 mkdir -p，"
                 "中间目录会一并建出来\n";

    fs::copy_file(root / "src" / "main.cpp", work / "output" / "backup.cpp",
                  fs::copy_options::overwrite_existing);
    std::cout << "  copy_file(..., overwrite_existing) 完成，目标大小 = "
              << fs::file_size(work / "output" / "backup.cpp") << " 字节\n";

    fs::copy(root / "src", work / "src_copy",
             fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    std::cout << "  copy(..., recursive) 递归复制整个 src 目录，复制后包含 "
              << std::distance(fs::directory_iterator{work / "src_copy"},
                               fs::directory_iterator{})
              << " 个条目\n";

    fs::rename(work / "output" / "backup.cpp", work / "output" / "renamed.cpp");
    std::cout << "  rename() 既是重命名也是移动（同一文件系统内是原子操作）\n";

    const bool removed = fs::remove(work / "output" / "renamed.cpp");
    std::cout << "  remove() 删单个文件/空目录，返回是否真的删掉了东西: " << std::boolalpha
              << removed << std::noboolalpha << '\n';
    std::cout << "    对不存在的文件 remove() 返回 false 而不是报错: " << std::boolalpha
              << fs::remove(work / "output" / "nothing.txt") << std::noboolalpha << '\n';

    const std::uintmax_t count = fs::remove_all(work);
    std::cout << "  remove_all(work) 递归删除，返回删掉的条目数 = " << count << '\n';

    std::cout << "  当前工作目录 current_path() = " << fs::current_path() << '\n';
    std::cout << "  临时目录 temp_directory_path() = " << fs::temp_directory_path() << '\n';

    std::cout << "  copy_options 常用值: overwrite_existing / skip_existing / update_existing /\n";
    std::cout << "                       recursive / copy_symlinks / directories_only\n";
}

}  // namespace demo4_operations

// ===========================================================================
// 5. 两套错误处理
// ===========================================================================
namespace demo5_errors
{

void run(const fs::path& root)
{
    title("5. 两套错误处理");

    const fs::path missing = root / "does_not_exist.txt";

    // 方式一：异常
    try
    {
        (void)fs::file_size(missing);
    }
    catch (const fs::filesystem_error& e)
    {
        std::cout << "  异常方式:\n";
        std::cout << "    e.what()          = " << e.what() << '\n';
        std::cout << "    e.path1()         = " << e.path1() << '\n';
        std::cout << "    e.code().message()= " << e.code().message() << '\n';
    }

    // 方式二：error_code（同名函数多一个 error_code& 参数的重载）
    std::error_code   ec;
    const std::uintmax_t size = fs::file_size(missing, ec);
    std::cout << "  错误码方式:\n";
    std::cout << "    返回值 = " << static_cast<std::intmax_t>(size)
              << " , ec 为真表示失败: " << std::boolalpha << static_cast<bool>(ec)
              << std::noboolalpha << '\n';
    std::cout << "    ec.message() = " << ec.message() << '\n';
    std::cout << "    ec == std::errc::no_such_file_or_directory : " << std::boolalpha
              << (ec == std::errc::no_such_file_or_directory) << std::noboolalpha << '\n';

    std::cout << "  怎么选：\n";
    std::cout << "    循环里遍历大量文件、失败是「预期内」的高频情况 -> error_code 版本\n";
    std::cout << "    一次性的关键操作、失败就该中止 -> 异常版本\n";
    std::cout << "  易错点：error_code 版本失败时返回值是未指定的，必须先查 ec 再用返回值\n";

    // 遍历不存在的目录：不用 error_code 会抛异常
    std::error_code iter_ec;
    const fs::directory_iterator it{root / "nowhere", iter_ec};
    std::cout << "  directory_iterator 也有 error_code 重载: 遍历不存在的目录，ec.message() = "
              << iter_ec.message() << "（没有抛异常）\n";
    (void)it;
}

}  // namespace demo5_errors

// ===========================================================================
// 6. 三个实战场景
// ===========================================================================
namespace demo6_realworld
{

// 场景 A：按扩展名统计文件数和总大小
std::map<std::string, std::pair<int, std::uintmax_t>> summarize(const fs::path& dir)
{
    std::map<std::string, std::pair<int, std::uintmax_t>> stats;
    std::error_code                                       ec;
    for (const auto& entry : fs::recursive_directory_iterator{dir, ec})
    {
        if (!entry.is_regular_file())
        {
            continue;
        }
        std::string ext = entry.path().extension().string();
        if (ext.empty())
        {
            ext = "(none)";
        }
        auto& [count, bytes] = stats[ext];
        ++count;
        bytes += entry.file_size();
    }
    return stats;
}

// 场景 B：按扩展名把文件分类到子目录
void organize(const fs::path& src)
{
    // 先收集，再操作——遍历过程中修改目录树是未定义行为
    std::vector<fs::path> files;
    for (const auto& entry : fs::directory_iterator{src})
    {
        if (entry.is_regular_file())
        {
            files.push_back(entry.path());
        }
    }
    for (const auto& file : files)
    {
        std::string ext = file.extension().string();
        ext             = ext.empty() ? std::string{"no_ext"} : ext.substr(1);
        const fs::path target_dir = src / ext;
        fs::create_directories(target_dir);
        fs::rename(file, target_dir / file.filename());
    }
}

// 场景 C：找出并删除所有空目录
int purge_empty_dirs(const fs::path& root)
{
    std::vector<fs::path> empties;
    for (const auto& entry : fs::recursive_directory_iterator{root})
    {
        if (entry.is_directory() && fs::is_empty(entry.path()))
        {
            empties.push_back(entry.path());
        }
    }
    for (const auto& dir : empties)
    {
        fs::remove(dir);
    }
    return static_cast<int>(empties.size());
}

void run(const fs::path& root)
{
    title("6. 三个实战场景");

    std::cout << "  场景 A：按扩展名统计（递归）\n";
    for (const auto& [ext, info] : summarize(root))
    {
        const auto& [count, bytes] = info;
        std::cout << "    " << std::left << std::setw(12) << ext << std::right << count
                  << " 个文件, 共 " << bytes << " 字节\n";
    }

    std::cout << "  场景 B：按扩展名分类整理\n";
    const fs::path messy = root / "downloads";
    write_file(messy / "a.txt", "x");
    write_file(messy / "b.txt", "y");
    write_file(messy / "c.png", "z");
    write_file(messy / "noext", "w");
    std::cout << "    整理前: ";
    for (const auto& e : fs::directory_iterator{messy}) std::cout << e.path().filename() << ' ';
    std::cout << '\n';
    organize(messy);
    std::cout << "    整理后: ";
    std::vector<std::string> after;
    for (const auto& e : fs::recursive_directory_iterator{messy})
    {
        after.push_back(fs::relative(e.path(), messy).string());
    }
    std::sort(after.begin(), after.end());
    for (const auto& s : after) std::cout << s << ' ';
    std::cout << '\n';
    std::cout << "    关键：先把路径收集到 vector，再做增删——"
                 "边遍历边改目录树是未定义行为\n";

    std::cout << "  场景 C：清理空目录\n";
    const int purged = purge_empty_dirs(root);
    std::cout << "    删除了 " << purged << " 个空目录（empty_dir、docs/drafts 等）\n";
}

}  // namespace demo6_realworld

int main()
{
    std::cout << "===== C++17 std::filesystem =====\n";

    demo1_path::run();

    const fs::path sandbox = demo2_status::make_sandbox();
    demo2_status::run(sandbox);
    demo3_iterate::run(sandbox);
    demo4_operations::run(sandbox);
    demo5_errors::run(sandbox);
    demo6_realworld::run(sandbox);

    // 清理沙盒
    std::error_code ec;
    const std::uintmax_t removed = fs::remove_all(sandbox, ec);
    std::cout << "\n清理沙盒: 删除了 " << removed << " 个条目";
    if (ec)
    {
        std::cout << "（出错: " << ec.message() << "）";
    }
    std::cout << "\n全部示例结束。\n";
    return 0;
}
