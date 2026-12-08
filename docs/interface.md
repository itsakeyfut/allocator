# 共通インタフェース（Allocator）

ヘッダ：`include/allocator/allocator.h`、`include/allocator/failing.h`

## 概念

Arena・Stack・Pool・Free List は、それぞれ関数の名前も引数も違う。
そのままでは、データ構造（Vector など）は「どのアロケータを使うか」をコードに直接書くしかなく、アロケータを差し替えられない。

そこで、どのアロケータも同じ形で呼べるように、**関数ポインタの表（vtable）と、アロケータ本体へのポインタ（ctx）の組**を 1 つの型 `Allocator` にまとめる。
データ構造は `Allocator` だけを受け取り、中身が Arena なのか `malloc` なのかを知らずに確保・解放できる。
これを**依存性の注入**と呼ぶ。C で多態（ポリモーフィズム）を実現する定番の方法で、C++ の仮想関数も内部では同じ仕組み（vtable）で動いている。

## 図

```
Allocator（値として渡す。中身はポインタ 2 つ）
  ctx    ──→ Arena（アロケータ本体。状態を持つ）
  vtable ──→ AllocatorVTable（アロケータの種類ごとに 1 つ。static const）
               alloc  = arena_vtable_alloc
               resize = arena_vtable_resize
               free   = arena_vtable_free
```

`allocator_alloc(a, size, align)` は `a.vtable->alloc(a.ctx, size, align)` を呼ぶだけ。

## API

| 関数 / マクロ | 説明 |
| --- | --- |
| `void *allocator_alloc(Allocator a, size_t size, size_t align)` | 確保する。失敗したら `nullptr`。`size == 0` も `nullptr` |
| `bool allocator_resize(Allocator a, void *ptr, size_t old_size, size_t new_size, size_t align)` | **その場で**大きさを変えられれば `true`。動かす必要があるなら何もせず `false` |
| `void *allocator_realloc(Allocator a, void *ptr, size_t old_size, size_t new_size, size_t align)` | 大きさを変える。その場で無理なら、新しく確保して中身をコピーし、古い方を解放する。失敗したら `nullptr` を返し、`ptr` はそのまま有効。`ptr` が `nullptr` なら `allocator_alloc` と同じ |
| `void allocator_free(Allocator a, void *ptr, size_t size, size_t align)` | 解放する。`ptr` が `nullptr` なら何もしない |
| `Allocator heap_allocator(void)` | `malloc` / `free` を使うアロケータ |
| `ALLOCATOR_NEW(a, T)` / `ALLOCATOR_DELETE(a, ptr)` | 型から `sizeof` と `alignof` を求めて確保・解放する |

各アロケータを `Allocator` として使うには、次の関数を使う。

| アロケータ | 関数 |
| --- | --- |
| Arena | `arena_interface(Arena *arena)` |
| Stack | `stack_allocator_interface(StackAllocator *stack)` |
| Pool | `pool_allocator_interface(PoolAllocator *pool)` |
| Free List | `free_list_allocator_interface(FreeListAllocator *list)` |
| 失敗注入 | `failing_allocator_interface(FailingAllocator *failing)` |

**契約**
- `free` / `resize` / `realloc` に渡す `size` と `align` は、確保したとき（または最後に大きさを変えたとき）と同じ値であること
- `Allocator` は ctx（アロケータ本体）を借りているだけ。本体より長く使ってはいけない
- 各アロケータ固有の制約はそのまま残る（Stack は逆順に解放する、Pool はブロックより大きいものは確保できない、など）

## 解放に size と align を渡す理由

`free(ptr)` はポインタしか受け取らないので、`malloc` は大きさを自分で覚えておく必要がある（ブロックの前のヘッダなど）。
このインタフェースでは、呼び出し側が大きさとアラインメントも渡す（sized deallocation）。
- Pool のように、ヘッダを持たないアロケータでも解放できる
- heap アロケータは、`align` を見て「自分でアラインメントをそろえたブロックかどうか」を判断できる
- 呼び出し側はたいてい大きさを知っている（Vector なら `cap * elem_size`）

Zig の `std.mem.Allocator` や C++17 の sized deallocation も同じ考え方である。

## 各アロケータの振る舞い

| アロケータ | free | resize で大きくする | resize で小さくする |
| --- | --- | --- | --- |
| heap | `free` を呼ぶ | できない（`realloc` は移動して行う） | できる（何もしない） |
| Arena | 何もしない | 最後に確保したブロックなら、その場で伸ばせる | できる（何もしない） |
| Stack | `stack_allocator_free`（逆順のみ） | 最後のブロックなら、その場で伸ばせる | 最後のブロックなら縮める |
| Pool | `pool_allocator_free` | ブロックの大きさまでなら、できる | できる |
| Free List | `free_list_allocator_free` | できない | できる（何もしない） |

「できる（何もしない）」は、実際の領域は大きいまま、利用者が小さく使うだけという意味である。

## heap アロケータの大きなアラインメント

`malloc` が保証するのは `alignof(max_align_t)`（多くの環境で 16）まで。
64 や 4096 のような大きなアラインメントを求められたら、多めに確保して中でそろえる。

```
raw（malloc が返したアドレス）
| (余り) | prefix | そろえたブロック ...               |
                  ^ 返すポインタ（align の倍数）
prefix = { raw }   解放のとき、これを読んで raw を free する
```

C11 の `aligned_alloc` を使えば自分で計算せずに済むが、Windows の C ランタイム（UCRT）にはないため、移植できる方法として自前で実装している。
解放のときは `align` を見て、そろえたブロックなら prefix から `raw` を取り出して `free` する。

## 失敗注入（FailingAllocator）

別のアロケータを包み、**決めた回数だけ成功したら、以降の確保をすべて失敗させる**アロケータ。
本物の `malloc` はめったに失敗しないので、確保に失敗したときの処理（エラー経路）は普通のテストでは通らない。FailingAllocator を使うと、好きな場所で失敗させられる。

- `fail_index`：何回目の確保から失敗させるか（0 なら最初から失敗）
- `alloc_count` / `free_count`：成功した確保と解放の回数。最後に一致していれば、メモリリークがない
- 大きくする方向の `resize` も、上限に達していれば失敗させる（その場で伸ばせるアロケータでも、失敗の経路を通せるように）

### 全失敗点テスト

`fail_index` を 0, 1, 2, … と増やしながら同じ処理を繰り返し、成功するまで続ける。
こうすると、処理の中の**すべての確保について、そこで失敗した場合**を 1 回ずつ試せる。
毎回 `alloc_count == free_count` を確かめれば、どの失敗の後でもリークしていないことが分かる。

Zig の `std.testing.FailingAllocator` と `checkAllAllocationFailures` が同じ仕組みである。

## 実装メモ

- **vtable は `static const`**：アロケータの種類ごとに 1 つだけ、読み取り専用の領域に置く。`Allocator` はそのアドレスを持つだけなので、コピーしても安い
- **`Allocator` は値で渡す**：中身はポインタ 2 つなので、ポインタで渡すのと大差ない。値で渡すと、`Allocator` 自体の寿命を気にしなくて済む
- **共通の検査は `allocator_*` 関数で行う**：`size == 0`、`align` が 2 の累乗か、`nullptr` の解放などは、各アロケータの vtable 関数に届く前に処理する
- **`allocator_realloc` の失敗**：新しい領域の確保に失敗したら、古い領域は解放せずにそのまま残す（C の `realloc` と同じ）。呼び出し側は、戻り値を一時変数で受けてから差し替える
- **Arena の resize で縮めても offset を戻さない**：戻すと、`arena_mark` で取った位置より手前に戻ることがあり、`arena_rewind` の前提（mark は現在位置より前）が崩れるため