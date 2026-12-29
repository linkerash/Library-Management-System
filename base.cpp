#include "base.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <iostream>
using namespace std;

//-------------------- 约定归还日期 --------------------

//严格按YYYY-MM-DD(年月日的格式)读取，先检查位数和分隔符，再写入结果。
static bool isLeapYear(int year){
    return year%400==0||(year%4==0&&year%100!=0);
}

static int daysInMonth(int year, int month) {
    static const int days[]={
        0, 31, 28, 31, 30, 31, 30,
        31, 31, 30, 31, 30, 31
    };

    if(month<1||month>12) return 0;
    if(month==2&&isLeapYear(year)) return 29;
    return days[month];
}
bool parseDate(const char* text, Date& date) {
    if (text==nullptr||strlen(text)!=10) return false;

    for (int i=0;i<10;i++){
        if (i==4||i==7) {
            if (text[i]!='-')return false;
        }else if(text[i]<'0'||text[i]>'9') {
            return false;
        }
    }
    Date result;
    if (sscanf(text,"%4d-%2d-%2d",&result.year, &result.month, &result.day)!=3) {
        return false;
    }

    if (result.year<1) return false;
    if (result.month< 1||result.month>12)return false;
    if (result.day<1||result.day>daysInMonth(result.year, result.month)) {
        return false;
    }
    date = result;
    return true;
}


//-------------------- 借阅信息单向链表 --------------------

BorrowList::BorrowList():head(nullptr),tail(nullptr),count(0) {}

BorrowList::~BorrowList(){
    clear();
}

const BorrowNode* BorrowList::find(const char* readerID)const{
    if(readerID==nullptr)return nullptr;
    for(const BorrowNode* p=head;p!=nullptr;p=p->next) {
        if(strcmp(p->readerID,readerID)==0)return p;
    }
    return nullptr;
}

bool BorrowList::append(const char* readerID, const Date& dueDate) {
    // 书证号不能截断，否则不同读者可能被认成同一个人。
    if(readerID==nullptr||readerID[0]=='\0')return false;
    if(strlen(readerID)>=READER_ID_LEN||find(readerID)!=nullptr)return false;

    BorrowNode* node=new BorrowNode;
    strcpy(node->readerID,readerID);
    node->dueDate=dueDate;
    node->next=nullptr;

    if(tail==nullptr)head=node;
    else tail->next=node;
    tail=node;
    count++;
    return true;
}

bool BorrowList::remove(const char* readerID) {
    if(readerID==nullptr) return false;
    BorrowNode* prev=nullptr;
    BorrowNode* p=head;
    while (p!=nullptr && strcmp(p->readerID,readerID)!=0) {
        prev=p;
        p=p->next;
    }
    if(p==nullptr) return false;

    // 只有一个节点时，删除它需要同时把head和tail置空。
    if(prev==nullptr) head=p->next;
    else prev->next=p->next;
    if(p==tail) tail=prev;

    delete p;
    count--;
    return true;
}

bool BorrowList::empty()const{
    return head==nullptr;
}

int BorrowList::size_()const{
    return count;
}

void BorrowList::clear() {
    while (head!=nullptr) {
        BorrowNode* p=head;
        head=head->next;
        delete p;
    }
    tail=nullptr;
    count=0;
}

void BorrowList::print()const{
    if(empty()){
        cout<<"暂无借阅记录。\n";
        return;
    }
    for(const BorrowNode* p=head; p!=nullptr; p=p->next){
        cout<<"书证号 "<<p->readerID<<"    约定归还日期 ";
        printDate(p->dueDate);
        cout<<'\n';
    }
}

//-------------------- 图书和 B+ 树初始化 --------------------

Book::Book():bookID(0),title(),author(),available(0),total(0){}

TreeNode::TreeNode(bool leaf)
    :isLeaf(leaf), keyCount(0), keys(), parent(nullptr),
      children(), books(), prev(nullptr), next(nullptr) {}

BPlusTree::BPlusTree() : root(nullptr), firstLeaf(nullptr), bookCount(0) {}

BPlusTree::~BPlusTree() {
    clear();
}

TreeNode* BPlusTree::createNode(bool isLeaf) {
    return new TreeNode(isLeaf);
}

//-------------------- 节点定位 --------------------

// 在有序关键字数组中二分查找第一个大于或等于 bookID 的位置。
// 若所有关键字都比它小，返回 keyCount，表示应当插在末尾。
int BPlusTree::findPosition(const TreeNode* node, int bookID) const {
    int left=0, right=node->keyCount;
    while(left<right){
        int mid=left+(right-left)/2;
        if (node->keys[mid]<bookID) left=mid+1;
        else right=mid;
    }
    return left;
}

TreeNode* BPlusTree::findLeaf(int bookID) const {
    TreeNode* node=root;
    while(node!=nullptr&&!node->isLeaf){
        int pos=findPosition(node,bookID);
        // 分隔键是右子树的最小书号，相等时进入右边的孩子。
        if (pos<node->keyCount&&node->keys[pos]==bookID)pos++;
        node=node->children[pos];
    }
    return node;
}

int BPlusTree::findChildIndex(const TreeNode* parent, const TreeNode* child) const {
    if (parent==nullptr||parent->isLeaf||child==nullptr)return -1;
    for(int i=0;i<=parent->keyCount;i++) {
        if(parent->children[i]==child)return i;
    }
    return -1;
}

//-------------------- 叶子节点内的插入与移除 --------------------

void BPlusTree::insertLeafEntry(TreeNode* leaf, int pos, Book* book) {
    assert(leaf != nullptr && leaf->isLeaf && book != nullptr);
    assert(pos >= 0 && pos <= leaf->keyCount && leaf->keyCount<M);

    // 从后向前腾出位置，书号和对应图书指针始终成对移动。
    for (int i = leaf->keyCount; i > pos; i--) {
        leaf->keys[i] = leaf->keys[i - 1];
        leaf->books[i] = leaf->books[i - 1];
    }
    leaf->keys[pos] = book->bookID;
    leaf->books[pos] = book;
    leaf->keyCount++;
}

Book* BPlusTree::removeLeafEntry(TreeNode* leaf, int pos) {
    assert(leaf != nullptr && leaf->isLeaf);
    assert(pos >= 0 && pos < leaf->keyCount);

    // 借位或合并时还要把这本书放入另一个叶子，此处只摘下指针。
    Book* book = leaf->books[pos];
    for (int i = pos; i < leaf->keyCount - 1; i++) {
        leaf->keys[i] = leaf->keys[i + 1];
        leaf->books[i] = leaf->books[i + 1];
    }
    leaf->keyCount--;
    leaf->keys[leaf->keyCount] = 0;
    leaf->books[leaf->keyCount] = nullptr;
    return book;
}

//-------------------- 内部节点内的插入与移除 --------------------

// keys[pos] 位于 children[pos] 和 children[pos+1] 之间。
// 例如分裂后插入右孩子用 pos+1，从左兄弟借来最左孩子用 pos。
void BPlusTree::insertInternalEntry(TreeNode* node, int pos, int key,TreeNode* child, bool rightChild) {
    assert(node != nullptr && !node->isLeaf && child != nullptr);
    assert(pos >= 0 && pos <= node->keyCount && node->keyCount < M);

    int childPos = rightChild ? pos + 1 : pos;
    for (int i = node->keyCount; i > pos; i--) {
        node->keys[i] = node->keys[i - 1];
    }
    for (int i = node->keyCount + 1; i > childPos; i--) {
        node->children[i] = node->children[i - 1];
    }
    node->keys[pos] = key;
    node->children[childPos] = child;
    child->parent = node;
    node->keyCount++;
}

TreeNode* BPlusTree::removeInternalEntry(TreeNode* node, int pos, bool rightChild) {
    assert(node != nullptr && !node->isLeaf);
    assert(pos >= 0 && pos < node->keyCount);

    int childPos = rightChild ? pos + 1 : pos;
    TreeNode* child = node->children[childPos];
    for (int i = pos; i < node->keyCount - 1; i++) {
        node->keys[i] = node->keys[i + 1];
    }
    for (int i = childPos; i < node->keyCount; i++) {
        node->children[i] = node->children[i + 1];
    }
    node->children[node->keyCount] = nullptr;
    node->keyCount--;
    node->keys[node->keyCount] = 0;
    child->parent = nullptr;
    return child;
}

//-------------------- 叶子节点的双向链表 --------------------

void BPlusTree::linkLeafAfter(TreeNode* prev, TreeNode* leaf) {
    assert(leaf!=nullptr&&leaf->isLeaf);
    assert(prev==nullptr||(prev->isLeaf && prev!=leaf));

    TreeNode* next = prev == nullptr ? firstLeaf : prev->next;
    leaf->prev = prev;
    leaf->next = next;
    if (prev == nullptr) firstLeaf = leaf;
    else prev->next = leaf;
    if (next != nullptr) next->prev = leaf;
}

void BPlusTree::unlinkLeaf(TreeNode* leaf) {
    assert(leaf != nullptr && leaf->isLeaf);
    if (leaf->prev == nullptr) firstLeaf = leaf->next;
    else leaf->prev->next = leaf->next;
    if (leaf->next != nullptr) leaf->next->prev = leaf->prev;
    leaf->prev = nullptr;
    leaf->next = nullptr;
}

//-------------------- 整棵树的释放与状态查询 --------------------

// 每个节点只沿父子关系访问一次，不沿 prev、next 或 parent 重复释放。
void BPlusTree::destroyTree(TreeNode* node) {
    if (node == nullptr) return;
    if (node->isLeaf) {
        for (int i = 0; i < node->keyCount; i++) {
            delete node->books[i];  // Book 析构时会自动释放自己的借阅链表
        }
    } else {
        for (int i = 0; i <= node->keyCount; i++) {
            destroyTree(node->children[i]);
        }
    }
    delete node;
}

void BPlusTree::clear() {
    destroyTree(root);
    root = nullptr;
    firstLeaf = nullptr;
    bookCount = 0;
}

bool BPlusTree::empty() const {
    return root == nullptr;
}

int BPlusTree::size_() const {
    return bookCount;
}
