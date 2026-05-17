/**
 * Búsqueda semántica con embeddings usando llama.cpp.
 * Compara Ball-Tree, KD-Tree y fuerza bruta en tiempo y memoria.
 *
 * Ejecutar:
 *   ./json_embeddings --model ../models/all-MiniLM-L6-v2.Q8_0.gguf
 *
 * En CMakeLists.txt cambiar las rutas de llama.cpp por las de su máquina.
 * Para cambiar el dataset modificar la variable dataset_file en el main.
 */

#include "arg.h"
#include "common.h"
#include "log.h"
#include "llama.h"
#include "BallTree.hpp"
#include "KDTree.hpp"

#include <Eigen/Dense>
#include <json/json.h>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <chrono>


struct LatamCitiesQA {
    Eigen::Matrix<float, Eigen::Dynamic, 1> embeddings;
    std::map<std::string, std::string> metadata;
};

// --- Helper Functions ---

static void batch_add_seq(llama_batch & batch, const std::vector<int32_t> & tokens, llama_seq_id seq_id) {
    size_t n_tokens = tokens.size();
    for (size_t i = 0; i < n_tokens; i++) {
        common_batch_add(batch, tokens[i], i, { seq_id }, true);
    }
}

static void batch_decode(llama_context * ctx, llama_batch & batch, float * output, int n_embd_out, int embd_norm) {
    const enum llama_pooling_type pooling_type = llama_pooling_type(ctx);

    llama_memory_clear(llama_get_memory(ctx), true);

    if (llama_decode(ctx, batch) < 0) {
        LOG_ERR("%s : failed to process\n", __func__);
        return;
    }

    for (int i = 0; i < batch.n_tokens; i++) {
        if (!batch.logits[i]) {
            continue;
        }

        const float * embd = nullptr;
        int embd_pos = 0;

        if (pooling_type == LLAMA_POOLING_TYPE_NONE) {
            embd = llama_get_embeddings_ith(ctx, i);
            embd_pos = i;
        } else {
            embd = llama_get_embeddings_seq(ctx, batch.seq_id[i][0]);
            embd_pos = batch.seq_id[i][0];
        }

        if (embd == nullptr) {
            LOG_ERR("%s : failed to get embeddings for token/seq %d\n", __func__, embd_pos);
            continue;
        }

        float * out = output + embd_pos * n_embd_out;
        common_embd_normalize(embd, out, n_embd_out, embd_norm);
    }
}

// --- Implementation Functions ---

std::vector<LatamCitiesQA> load_latam_dataset(const std::string & filename, std::vector<std::string> & questions) {
    std::vector<LatamCitiesQA> dataset;
    std::ifstream file(filename);
    if (!file.is_open()) {
        LOG_ERR("%s: failed to open %s\n", __func__, filename.c_str());
        return dataset;
    }

    std::string line;
    Json::Value root;
    Json::CharReaderBuilder builder;
    std::string errs;

    while (std::getline(file, line)) {
        if (line.empty()) continue;
        std::unique_ptr<Json::CharReader> reader(builder.newCharReader());
        if (reader->parse(line.c_str(), line.c_str() + line.length(), &root, &errs)) {
            LatamCitiesQA item;
            item.metadata["question"] = root.get("question", "").asString();
            item.metadata["city"] = root.get("city", "").asString();
            item.metadata["country"] = root.get("country", "").asString();
            item.metadata["topic"] = root.get("topic", "").asString();
            item.metadata["answer"] = root.get("answer", "").asString(); // Keep answer for display
            
            if (root.isMember("metadata") && root["metadata"].isObject()) {
                for (auto const& id : root["metadata"].getMemberNames()) {
                    item.metadata[id] = root["metadata"][id].asString();
                }
            }

            questions.push_back(root.get("question", "").asString());
            dataset.push_back(item);
        } else {
            LOG_WRN("%s: failed to parse JSON line: %s\n", __func__, errs.c_str());
        }
    }

    LOG_INF("%s: Loaded %zu items from %s\n", __func__, dataset.size(), filename.c_str());
    return dataset;
}

void compute_embeddings(
    const llama_model * model,
    llama_context * ctx,
    const common_params & params,
    const std::vector<std::string> & texts,
    std::vector<Eigen::Matrix<float, Eigen::Dynamic, 1>> & output_embeddings
) {
    const llama_vocab * vocab = llama_model_get_vocab(model);
    const int n_embd_out = llama_model_n_embd_out(model);
    const enum llama_pooling_type pooling_type = llama_pooling_type(ctx);

    std::vector<std::vector<int32_t>> inputs;
    for (const auto & text : texts) {
        inputs.push_back(common_tokenize(ctx, text, true, true));
    }

    for (size_t i = 0; i < inputs.size(); i++) {
        if (inputs[i].size() > params.n_batch) {
            LOG_ERR("%s: input %zu exceeds batch size (%zu > %d)\n", __func__, i, inputs[i].size(), (int)params.n_batch);
            return;
        }
    }

    int n_embd_count = (pooling_type == LLAMA_POOLING_TYPE_NONE) ? 0 : (int)inputs.size();
    if (pooling_type == LLAMA_POOLING_TYPE_NONE) {
        for (const auto & inp : inputs) n_embd_count += (int)inp.size();
    }

    std::vector<float> embeddings_buffer(n_embd_count * n_embd_out, 0);
    float * emb_ptr = embeddings_buffer.data();

    struct llama_batch batch = llama_batch_init(params.n_batch, 0, 1);
    const int n_seq_max = llama_max_parallel_sequences();

    int e = 0; // number of embeddings already stored
    int s = 0; // number of prompts in current batch
    for (int k = 0; k < (int)inputs.size(); k++) {
        auto & inp = inputs[k];
        if (batch.n_tokens + (int)inp.size() > (int)params.n_batch || s >= n_seq_max) {
            float * out = emb_ptr + e * n_embd_out;
            batch_decode(ctx, batch, out, n_embd_out, params.embd_normalize);
            e += (pooling_type == LLAMA_POOLING_TYPE_NONE) ? batch.n_tokens : s;
            s = 0;
            common_batch_clear(batch);
        }
        batch_add_seq(batch, inp, s);
        s += 1;
    }

    if (batch.n_tokens > 0) {
        float * out = emb_ptr + e * n_embd_out;
        batch_decode(ctx, batch, out, n_embd_out, params.embd_normalize);
    }

    if (pooling_type != LLAMA_POOLING_TYPE_NONE) {
        output_embeddings.resize(texts.size());
        for (int i = 0; i < (int)texts.size(); ++i) {
            output_embeddings[i].resize(n_embd_out);
            for (int j = 0; j < n_embd_out; ++j) {
                output_embeddings[i](j) = embeddings_buffer[i * n_embd_out + j];
            }
        }
    }

    llama_batch_free(batch);
}

// --- Main ---

int main(int argc, char ** argv) {
    common_params params;

    // Parsear argumentos
    std::string dataset_file = "../dataset/latam_cities_10000.jsonl";
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--dataset" && i + 1 < argc) {
            dataset_file = argv[++i];
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "Usage: " << argv[0] << " [options]\n";
            std::cout << "Options:\n";
            std::cout << "  --dataset <file>    Dataset file to load (default: dataset/latam_cities_1000.jsonl)\n";
            std::cout << "  --help, -h          Show this help message\n";
            std::cout << "Other options are passed to llama.cpp\n";
            return 0;
        }
    }

    if (!common_params_parse(argc, argv, params, LLAMA_EXAMPLE_EMBEDDING)) {
        return 1;
    }

    common_init();

    params.embedding = true;

    if (params.n_parallel == 1) {
        params.kv_unified = true;
        params.n_parallel = llama_max_parallel_sequences();
    }

    if (params.n_batch < params.n_ctx) {
        params.n_batch = params.n_ctx;
    }

    if (params.attention_type != LLAMA_ATTENTION_TYPE_CAUSAL) {
        params.n_ubatch = params.n_batch;
    }

    llama_backend_init();
    llama_numa_init(params.numa);

    auto llama_init = common_init_from_params(params);
    auto * model = llama_init->model();
    auto * ctx = llama_init->context();

    if (model == NULL) {
        LOG_ERR("%s: unable to load model\n", __func__);
        return 1;
    }

    // 1. Cargar dataset
    std::vector<std::string> questions;
    std::vector<LatamCitiesQA> dataset = load_latam_dataset(dataset_file, questions);

    if (dataset.empty()) {
        LOG_ERR("%s: no data to process\n", __func__);
        return 1;
    }

    // 2. Generar embeddings del dataset
    std::vector<Eigen::Matrix<float, Eigen::Dynamic, 1>> dataset_embeddings;
    compute_embeddings(model, ctx, params, questions, dataset_embeddings);

    for (size_t i = 0; i < dataset.size(); ++i) {
        dataset[i].embeddings = dataset_embeddings[i];
    }

    // 3. Convertir embeddings de Dynamic a estatico para KDTree (384 dimensiones)
    std::vector<Eigen::Matrix<float, 384, 1>> puntos_kd;
    for (const auto& emb : dataset_embeddings) {
        Eigen::Matrix<float, 384, 1> v = emb;
        puntos_kd.push_back(v);
    }

    // 4. Construir Ball-Tree y medir tiempo
    std::cout << "\n========================================\n";
    std::cout << "Construyendo arboles de busqueda...\n";

    auto t_ini_bt = std::chrono::high_resolution_clock::now();
    BallTree arbol_bt(dataset_embeddings, 40);
    auto t_fin_bt = std::chrono::high_resolution_clock::now();
    double tiempo_construccion_bt = std::chrono::duration<double, std::milli>(
        t_fin_bt - t_ini_bt).count();

    // 5. Construir KD-Tree y medir tiempo
    auto t_ini_kd = std::chrono::high_resolution_clock::now();
    KDTree<float, 384> arbol_kd(puntos_kd);
    auto t_fin_kd = std::chrono::high_resolution_clock::now();
    double tiempo_construccion_kd = std::chrono::duration<double, std::milli>(
        t_fin_kd - t_ini_kd).count();

    // 6. Imprimir tiempos de construccion y memoria
    std::cout << "[Construccion] Ball-Tree : " << tiempo_construccion_bt << " ms\n";
    std::cout << "[Construccion] KD-Tree   : " << tiempo_construccion_kd << " ms\n";
    std::cout << "[Memoria] Fuerza Bruta   : " << (dataset_embeddings.size() * 384 * sizeof(float)) / 1024.0 << " KB\n";
    std::cout << "[Memoria] Ball-Tree      : " << arbol_bt.memoriaBytes() / 1024.0 << " KB\n";
    std::cout << "[Memoria] KD-Tree        : " << arbol_kd.memoriaBytes() / 1024.0 << " KB\n";
    std::cout << "========================================\n";

    LOG_INF("%s: Dataset procesado. Listo para consultas.\n", __func__);

    // 7. Loop interactivo
    std::string query;
    while (true) {
        std::cout << "\nIngrese consulta (o 'exit' para salir): ";
        if (!std::getline(std::cin, query) || query == "exit") {
            break;
        }
        if (query.empty()) continue;

        // Generar embedding de la consulta
        std::vector<Eigen::Matrix<float, Eigen::Dynamic, 1>> query_emb_vec;
        compute_embeddings(model, ctx, params, {query}, query_emb_vec);

        if (query_emb_vec.empty()) continue;
        const auto& query_emb = query_emb_vec[0];

        // Convertir query a estatico para KDTree
        Eigen::Matrix<float, 384, 1> query_emb_kd = query_emb;

        // ── Busqueda fuerza bruta ──────────────────────────────────────────
        auto t1 = std::chrono::high_resolution_clock::now();

        std::vector<std::pair<float, int>> similarities;
        for (int i = 0; i < (int)dataset.size(); ++i) {
            float sim = query_emb.dot(dataset[i].embeddings);
            similarities.push_back({sim, i});
        }
        std::sort(similarities.begin(), similarities.end(),
            [](const std::pair<float, int>& a, const std::pair<float, int>& b) {
                return a.first > b.first;
            });

        auto t2 = std::chrono::high_resolution_clock::now();
        double tiempo_fb = std::chrono::duration<double, std::milli>(t2 - t1).count();

        // ── Busqueda Ball-Tree ─────────────────────────────────────────────
        auto t3 = std::chrono::high_resolution_clock::now();

        auto resultados_bt = arbol_bt.buscarKVecinos(query_emb, 3);

        auto t4 = std::chrono::high_resolution_clock::now();
        double tiempo_bt = std::chrono::duration<double, std::milli>(t4 - t3).count();

        // ── Busqueda KD-Tree ───────────────────────────────────────────────
        auto t5 = std::chrono::high_resolution_clock::now();

        size_t kd_idx;
        float  kd_dist;
        arbol_kd.nearestNeighbor(query_emb_kd, kd_idx, kd_dist);

        auto t6 = std::chrono::high_resolution_clock::now();
        double tiempo_kd = std::chrono::duration<double, std::milli>(t6 - t5).count();

        // ── Imprimir benchmark ─────────────────────────────────────────────
        std::cout << "\n========================================\n";
        std::cout << "[Busqueda] Fuerza bruta : " << tiempo_fb << " ms\n";
        std::cout << "[Busqueda] Ball-Tree    : " << tiempo_bt << " ms\n";
        std::cout << "[Busqueda] KD-Tree      : " << tiempo_kd << " ms\n";
        std::cout << "========================================\n";

        // ── Resultados Ball-Tree ───────────────────────────────────────────
        std::cout << "\nTop 3 Matches (Ball-Tree):\n";
        for (int i = 0; i < (int)resultados_bt.size(); ++i) {
            size_t idx = resultados_bt[i].second;
            float  dist = resultados_bt[i].first;
            std::cout << i + 1 << ". [Dist: " << dist << "] "
                      << dataset[idx].metadata["city"] << " (" << dataset[idx].metadata["country"] << ")\n";
            std::cout << "   Q: " << dataset[idx].metadata["question"] << "\n";
            std::string ans = dataset[idx].metadata["answer"];
            if (ans.length() > 200) ans = ans.substr(0, 197) + "...";
            std::cout << "   A: " << ans << "\n\n";
        }

        // ── Resultado KD-Tree ──────────────────────────────────────────────
        std::cout << "Top Match (KD-Tree):\n";
        std::cout << "1. [Dist: " << kd_dist << "] "
                  << dataset[kd_idx].metadata["city"] << " (" << dataset[kd_idx].metadata["country"] << ")\n";
        std::cout << "   Q: " << dataset[kd_idx].metadata["question"] << "\n";
        std::string ans_kd = dataset[kd_idx].metadata["answer"];
        if (ans_kd.length() > 200) ans_kd = ans_kd.substr(0, 197) + "...";
        std::cout << "   A: " << ans_kd << "\n\n";

        // ── Resultado Fuerza Bruta ─────────────────────────────────────────
        std::cout << "Top 3 Matches (Fuerza Bruta):\n";
        for (int i = 0; i < std::min(3, (int)similarities.size()); ++i) {
            int idx = similarities[i].second;
            float score = similarities[i].first;
            std::cout << i + 1 << ". [Score: " << score << "] "
                      << dataset[idx].metadata["city"] << " (" << dataset[idx].metadata["country"] << ")\n";
            std::cout << "   Q: " << dataset[idx].metadata["question"] << "\n";
            std::string ans = dataset[idx].metadata["answer"];
            if (ans.length() > 200) ans = ans.substr(0, 197) + "...";
            std::cout << "   A: " << ans << "\n\n";
        }
    }

    // 8. Cleanup
    llama_backend_free();

    return 0;
}