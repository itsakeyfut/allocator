# Stack Allocator（スタックアロケータ）

ヘッダ：`include/allocator/stack.h`

## 概念

Arena に「最後に確保したものから順に解放する」機能を足したアロケータ。
確保のたびに、ブロックの直前に小さなヘッダを書き込み、「確保する前はどこまで使っていたか」を記録しておく。
解放するときはヘッダを読み、その位置まで巻き戻す。

解放できるのは、常に最後に確保したブロックだけ（LIFO：Last In, First Out）。
関数呼び出しで使われる「コールスタック」と同じ順序の規則である。

## 図

```
buf                                                              buf + cap
|pad|H| A |pad|H|  B  |pad|H| C |............空き.....................|
        ^             ^          ^ offset
                                 last = C の先頭
```

- `H` はヘッダ。直後のブロックを確保する前の `offset` と `last` を記録している
- 確保：パディング → ヘッダ → ブロックの順に置き、`offset` と `last` を進める
- 解放：`last`（最後のブロック）の直前のヘッダを読み、`offset` と `last` を確保前の値に戻す

```
free(C) の後：
|pad|H| A |pad|H|  B  |.......................空き..........................|
                      ^ offset
              last = B の先頭
```

## 計算量

| 操作 | 計算量 |
| --- | --- |
| 確保 | O(1) |
| 解放（最後のブロックのみ） | O(1) |
| 全解放（reset） | O(1) |

## 長所と短所

**長所**
- Arena とほぼ同じ速さで、しかも個別に解放できる
- 外部断片化が起きない（空きは常に末尾の 1 か所だけ）
- 解放の順序が決まっているので、メモリの使われ方が予測しやすい

**短所**
- 解放は確保の逆順でなければならない。順序を守れないデータには使えない
- ブロックごとにヘッダの分だけ余分なメモリを使う（このライブラリでは 16 バイト。64 ビット環境）
- 順序を間違えた解放は、リリースビルドでは検出できず、使用中のブロックを壊す

## Arena の mark / rewind との違い

Arena の `mark` / `rewind` でも「後から確保したものを先に解放する」ことはできる。違いは、**巻き戻し先を誰が覚えているか**である。

| | Arena の mark / rewind | Stack Allocator |
| --- | --- | --- |
| 巻き戻し先の記録 | 呼び出し側が `ArenaMark` を持っておく | アロケータがヘッダに書いておく |
| 解放に必要なもの | mark | 確保したポインタだけ（`free` と同じ使い勝手） |
| 余分なメモリ | なし | ブロックごとにヘッダ |

ポインタだけで解放できるので、後で作る共通インタフェース（`malloc` / `free` と同じ形）に合わせやすい。

## 用途

- **ゲームエンジンのレベル読み込み**：共通アセット → ステージのアセット → エリアのアセット、と段階的に積み、エリアを出るときはエリアの分だけ、ステージを出るときはステージの分まで、逆順に捨てる
- **入れ子になった処理の作業領域**：再帰的な処理（構文解析、木の走査など）で、呼び出しの深さに合わせて作業用メモリを積んだり降ろしたりする
- **一時バッファ**：関数の入口で確保し、出口で解放する。C の可変長配列（VLA）や `alloca` の代わりに、大きさの上限を自分で管理できる

## 実例

- ゲームエンジンでは「Stack Allocator」「Double-ended Stack Allocator」（両端から積む）として定番。『Game Engine Architecture』（Jason Gregory）で紹介されている
- Zig の `std.heap.FixedBufferAllocator` は、最後に確保したブロックだけは解放・リサイズできる（Stack Allocator と Arena の中間）

## API

| 関数 | 説明 |
| --- | --- |
| `void stack_allocator_init(StackAllocator *stack, void *buf, size_t cap)` | `buf` から `cap` バイトを切り分ける。`buf` は `nullptr` でもよいが、そのときは `cap` は 0 |
| `void *stack_allocator_alloc(StackAllocator *stack, size_t size, size_t align)` | `align` 境界にそろった `size` バイトを確保する。足りなければ `nullptr`。`size == 0` も `nullptr` |
| `void stack_allocator_free(StackAllocator *stack, void *ptr)` | 最後に確保したブロックを解放する。`ptr` が `nullptr` なら何もしない |
| `void stack_allocator_reset(StackAllocator *stack)` | すべての確保を捨てる |
| `Allocator stack_allocator_interface(StackAllocator *stack)` | 共通インタフェースとして使う（[interface.md](interface.md)） |

**契約**（破ると `assert` で止まる）
- `stack` は `nullptr` でないこと
- `align` は 2 の累乗であること
- `stack_allocator_free` に渡す `ptr` は、このアロケータで**最後に確保した**（まだ解放していない）ブロックであること

**失敗しても状態は変わらない**：`stack_allocator_alloc` が `nullptr` を返したとき、`offset` と `last` は変わらない。

**ライフタイム**：解放したブロックの領域は、次の確保ですぐ再利用される。

## 実装メモ

- **状態**：`offset` は使用中の領域の末尾、`last` は最後のブロックの先頭（`buf` からのバイト数）。何も確保していないときは `last == 0`。ブロックの前には必ずヘッダがあるので、ブロックの先頭が 0 になることはなく、0 を「なし」の印に使える
- **ヘッダの中身**：`prev_offset`（確保前の `offset`）と `prev_last`（確保前の `last`）。`prev_last` を持つことで、解放後も「次に解放してよいブロック」が分かり、続けて解放できる。ヘッダは連結リストのように、1 つ前のブロックをたどる鎖になっている
- **ヘッダのアラインメント**：ブロックのアラインメントを `max(align, alignof(StackHeader))` にそろえる。`sizeof(StackHeader)` は `alignof(StackHeader)` の倍数なので、ブロックの直前に置いたヘッダも自動的にそろう
- **パディングの位置**：パディングはヘッダの前に置く。「ヘッダの直後がそろった位置になる」ように、`buf + offset + sizeof(StackHeader)` に対してパディングを計算する
- **ヘッダの読み書きは `memcpy`**：`unsigned char` の配列の中を `StackHeader *` にキャストして直接読み書きすると、C の strict aliasing 規則に触れるおそれがある。`memcpy` なら規則に触れず、最適化で単なる読み書きに置き換わるので遅くもならない
- **順序違反の検出**：`free` に渡されたポインタの位置が `last` と一致するかを `assert` で確かめる。cuno には「異常終了を期待するテスト」がないので、この契約違反そのものはテストしていない
- **ヘッダの型は非公開**：`StackHeader` は `src/stack.c` の中だけで定義する。利用者がヘッダの形に依存しないので、後から中身を変えても公開 API は壊れない
