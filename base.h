
#ifndef LIBRARY_BASE_H
#define LIBRARY_BASE_H

#include <climits>
#include <new>

const int M = 5;                     // B+ 树的阶数，即内部节点最多有几个孩子
static_assert(M >= 3, "B+ 树的阶数至少为 3");

const int MAX_KEYS = M - 1;          // 节点正常情况下最多能放的关键字数
const int MIN_INTERNAL_KEYS = (M + 1) / 2 - 1;  // 非根内部节点，向上取整 M/2 后减 1
const int MIN_LEAF_KEYS = M / 2;     // 非根叶子节点，等于向上取整 (M-1)/2
const bool SHOW_PROCESS = true;      // 是否显示分裂、借位、合并等算法过程

// 字符数组长度按字节计算，包含结尾的 '\0'
const int TITLE_LEN = 128;
const int AUTHOR_LEN = 64;
const int READER_ID_LEN = 32;

// 手写动态数组。模板的实现放在头文件中，供各个源文件直接使用。
template <typename T>
class Vector {
private:
    T* data;
    int count;
    int capacity;

    // 扩容和拷贝都需要把前 count 个有效元素复制到新数组中。
    T* copyData(int newCapacity) const {
        if (newCapacity == 0) return nullptr;
        T* newData = new T[newCapacity];
        try {
            for (int i = 0; i < count; i++) {
                newData[i] = data[i];
            }
        } catch (...) {
            delete[] newData;
            throw;
        }
        return newData;
    }

    // 容量不足时翻倍，resize 一次要求更多空间时直接扩到所需大小。
    void reallocate(int minCapacity) {
        int newCapacity = capacity == 0 ? 4 : capacity;
        if (capacity > 0 && capacity <= INT_MAX / 2) newCapacity = capacity * 2;
        if (newCapacity < minCapacity) newCapacity = minCapacity;
        T* newData = copyData(newCapacity);
        delete[] data;
        data = newData;
        capacity = newCapacity;
    }

public:
    Vector() : data(nullptr), count(0), capacity(0) {}

    explicit Vector(int n) : data(nullptr), count(0), capacity(0) {
        if (n > 0) {
            data = new T[n]();
            count = capacity = n;
        }
    }

    Vector(const Vector<T>& other)
        : data(other.copyData(other.count)), count(other.count), capacity(other.count) {}

    Vector<T>& operator=(const Vector<T>& other) {
        if (this == &other) return *this;
        T* newData = other.copyData(other.count);
        delete[] data;
        data = newData;
        count = capacity = other.count;
        return *this;
    }

    ~Vector() {
        delete[] data;
    }

    void push_back(const T& value) {
        if (count == capacity) {
            if (capacity == INT_MAX) throw std::bad_array_new_length();
            // 例如 v.push_back(v[0])，扩容前要先保存旧数组中的值。
            T temp = value;
            reallocate(count + 1);
            data[count] = temp;
        } else {
            data[count] = value;
        }
        count++;
    }

    void pop_back() {
        if (count > 0) count--;
    }

    void clear() {
        count = 0;
    }

    void resize(int n) {
        if (n < 0) return;
        if (n > capacity) reallocate(n);
        // 缩小后再次扩大时，也要清掉原来位置上的旧值。
        for (int i = count; i < n; i++) {
            data[i] = T();
        }
        count = n;
    }

    int size_() const {
        return count;
    }

    T& operator[](int index) {
        return data[index];
    }

    const T& operator[](int index) const {
        return data[index];
    }
};

//日期和借阅信息
struct Date {
    int year;
    int month;
    int day;
};

//检查日期格式是否正确
bool parseDate(const char* text, Date& date);
void printDate(const Date& date);

struct BorrowNode {
    char readerID[READER_ID_LEN];    //书证号，保留字母和开头的0
    Date dueDate;                    //约定归还日期
    BorrowNode* next;
};

//一种书对应一条单向链表，每个节点代表一本尚未归还的副本。
class BorrowList {
private:
    BorrowNode* head;//头节点
    BorrowNode* tail;//尾节点
    int count;//当前借阅数量

public:
    BorrowList();
    ~BorrowList();

    // 链表独占它的所有节点，禁止两个链表通过浅拷贝共用一组节点。
    BorrowList(const BorrowList&) = delete;
    BorrowList& operator=(const BorrowList&) = delete;

    const BorrowNode* find(const char* readerID) const;  //查找
    bool append(const char* readerID, const Date& dueDate);  //添加
    bool remove(const char* readerID);                   //删除
    bool empty() const;
    int size_() const;
    const BorrowNode* first() const { return head; }  //保存时按借阅顺序读取
    void clear();
    void print() const;
};

struct Book {
    int bookID;                      // 唯一书号，插入树后保持不变
    char title[TITLE_LEN];           // 书名
    char author[AUTHOR_LEN];         // 作者
    int available;                   // 现存量，即当前可借数量
    int total;                       // 总库存量，等于available+borrowList.size_()
    BorrowList borrowList;

    Book();                          // 书号和库存置零，书名、作者及借阅链表置空
};

//B+树节点

struct TreeNode {
    // 所有节点共用。数组多留一个位置，用于先插入再处理上溢。
    bool isLeaf;
    int keyCount;                    // 有效关键字的下标为0到keyCount-1
    int keys[M];
    TreeNode* parent;                // 根节点的parent为nullptr

    // 内部节点有keyCount+1个孩子。
    // keys[i]等于children[i+1]子树的最小书号，查找遇到相等值时向右走。
    TreeNode* children[M+1];

    // 叶子节点的 keys[i]与books[i] 一一对应，移动时必须同步。
    Book* books[M];
    TreeNode* prev;                  // 前一个叶子节点
    TreeNode* next;                  // 后一个叶子节点

    explicit TreeNode(bool leaf);   // 初始关键字数为 0，所有指针置空
};

//-------------------- M 阶 B+ 树 ADT --------------------

class BPlusTree {
private:
    TreeNode* root;                  // 根节点
    TreeNode* firstLeaf;             // 最左侧叶子，作为升序遍历的起点
    int bookCount;                   // 图书种类数，仅新增或注销书号时改变
    bool traceInserts = SHOW_PROCESS; // 从文件重建索引时可临时关闭逐条插入提示

    // 成员 A（base.cpp）负责节点定位、单个节点内的操作及叶子链表维护。
    TreeNode* createNode(bool isLeaf);
    TreeNode* findLeaf(int bookID) const;  // 返回候选叶子，空树返回 nullptr
    int findPosition(const TreeNode* node, int bookID) const;  // 首个 >= bookID 的位置，无则返回 keyCount
    int findChildIndex(const TreeNode* parent, const TreeNode* child) const;

    // 以下四个函数维护本节点的 keyCount，不改变全树的 bookCount。
    // 移除条目时返回被摘下的指针，由调用方决定转移还是释放。
    void insertLeafEntry(TreeNode* leaf, int pos, Book* book);
    Book* removeLeafEntry(TreeNode* leaf, int pos);

    // pos 是分隔键下标。rightChild 为 true 时操作孩子 pos+1，为 false 时操作孩子 pos。
    // 插入时同步设置孩子的 parent，移除时解除原父子关系。
    void insertInternalEntry(TreeNode* node, int pos, int key, TreeNode* child,
                             bool rightChild = true);
    TreeNode* removeInternalEntry(TreeNode* node, int pos, bool rightChild = true);

    void linkLeafAfter(TreeNode* prev, TreeNode* leaf);  // prev 为空时插到链表头部
    void unlinkLeaf(TreeNode* leaf);                    // 摘下叶子，必要时更新 firstLeaf
    void destroyTree(TreeNode* node);                   // 只沿孩子指针递归，图书由叶子释放

    // 成员 B（insert_delete.cpp）负责上溢、下溢、分隔键和根节点的调整。
    void splitLeaf(TreeNode* leaf);
    void splitInternal(TreeNode* node);
    void insertIntoParent(TreeNode* left, int key, TreeNode* right);
    void updateParentKey(TreeNode* node);  // 子树最小书号变化时，向上更新受影响的分隔键
    void fixUnderflow(TreeNode* node);

    // 借位和合并只在同一父节点的相邻兄弟之间进行。合并时保留左节点。
    void borrowFromLeft(TreeNode* node, TreeNode* left);
    void borrowFromRight(TreeNode* node, TreeNode* right);
    void mergeLeaf(TreeNode* left, TreeNode* right);
    void mergeInternal(TreeNode* left, TreeNode* right);
    void adjustRoot();

    // 成员 C（main.cpp）负责树形显示。hasNext 记录各层是否还要画竖线。
    int getHeight() const;            // 空树为 0 层，只有根节点为 1 层
    void printTree(const TreeNode* node, Vector<bool>& hasNext) const;
    void printLeafChain() const;

public:
    // 成员 A
    BPlusTree();
    ~BPlusTree();
    BPlusTree(const BPlusTree&) = delete;
    BPlusTree& operator=(const BPlusTree&) = delete;

    void clear();
    bool empty() const;
    int size_() const;

    // 成员 B。插入成功后由树接管 book，失败时仍由调用方管理。
    bool Insert(Book* book);
    void setInsertTrace(bool enabled) { traceInserts = SHOW_PROCESS && enabled; }
    bool Delete(int bookID);          // 业务层先确认无在借记录，删除成功时释放图书

    // 成员 C。查找结果由树持有，注销该书或清空树后指针失效。
    Book* Search(int bookID);         // 找不到返回 nullptr
    void Ascend(void (*visit)(const Book&)) const;
    // 带状态的访问函数也能复用升序遍历，例如保存时需要使用当前打开的文件。
    template <typename Visitor>
    void forEachBook(Visitor visit) const {
        for (const TreeNode* leaf = firstLeaf; leaf != nullptr; leaf = leaf->next) {
            for (int i = 0; i < leaf->keyCount; i++) {
                visit(*leaf->books[i]);
            }
        }
    }
    void display() const;             // 显示树形结构和叶子链表
};

#endif  // LIBRARY_BASE_H
