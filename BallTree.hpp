#ifndef BALLTREE_HPP
#define BALLTREE_HPP

#include <Eigen/Dense>
#include <vector>
#include <memory>
#include <algorithm>
#include <numeric>
#include <limits>
#include <cassert>

using VectorXs = Eigen::Matrix<float, Eigen::Dynamic, 1>;

struct NodoBallTree {
    VectorXs centroide;
    float    radio;
    std::vector<size_t> indices;
    std::unique_ptr<NodoBallTree> izquierda;
    std::unique_ptr<NodoBallTree> derecha;

    NodoBallTree() : radio(0.0f) {}

    bool es_hoja() const {
        return izquierda == nullptr && derecha == nullptr;
    }
};

class BallTree {
public:

    BallTree(const std::vector<VectorXs>& puntos, int tamanoCasoBase = 40)
        : puntos_(puntos), tamanoCasoBase_(tamanoCasoBase)
    {
        assert(!puntos.empty() && "El dataset no puede estar vacio");
        std::vector<size_t> indices(puntos.size());
        std::iota(indices.begin(), indices.end(), 0);
        raiz_ = construir(indices, 0, (int)indices.size());
    }

    size_t buscarVecinoMasCercano(const VectorXs& consulta) const
    {
        size_t mejorIndice    = 0;
        float  mejorDistancia = std::numeric_limits<float>::max();
        buscarNN(raiz_.get(), consulta, mejorIndice, mejorDistancia);
        return mejorIndice;
    }

    std::vector<std::pair<float, size_t>> buscarKVecinos(const VectorXs& consulta, int k) const
    {
        std::vector<std::pair<float, size_t>> heap;
        heap.reserve(k + 1);
        buscarKNN(raiz_.get(), consulta, k, heap);
        std::sort(heap.begin(), heap.end(),
            [](const auto& a, const auto& b) {
                return a.first < b.first;
            });
        return heap;
    }

    size_t memoriaBytes() const {
        return estimarMemoria(raiz_.get());
    }

private:

    const std::vector<VectorXs>& puntos_;
    int tamanoCasoBase_;
    std::unique_ptr<NodoBallTree> raiz_;

    std::unique_ptr<NodoBallTree> construir(std::vector<size_t>& indices, int inicio, int fin)
    {
        auto nodo    = std::make_unique<NodoBallTree>();
        int cantidad = fin - inicio;
        int d        = (int)puntos_[indices[inicio]].size();

        nodo->centroide = VectorXs::Zero(d);
        for (int i = inicio; i < fin; ++i)
            nodo->centroide += puntos_[indices[i]];
        nodo->centroide /= (float)cantidad;

        nodo->radio = 0.0f;
        for (int i = inicio; i < fin; ++i) {
            float dist = (puntos_[indices[i]] - nodo->centroide).norm();
            if (dist > nodo->radio)
                nodo->radio = dist;
        }

        if (cantidad <= tamanoCasoBase_) {
            nodo->indices.assign(indices.begin() + inicio, indices.begin() + fin);
            return nodo;
        }

        int eje   = ejeMayorVarianza(indices, inicio, fin, d);
        int medio = inicio + cantidad / 2;

        std::nth_element(
            indices.begin() + inicio,
            indices.begin() + medio,
            indices.begin() + fin,
            [&](size_t a, size_t b) {
                return puntos_[a](eje) < puntos_[b](eje);
            }
        );

        nodo->izquierda = construir(indices, inicio, medio);
        nodo->derecha   = construir(indices, medio,  fin);

        return nodo;
    }

    int ejeMayorVarianza(const std::vector<size_t>& indices, int inicio, int fin, int d)
    {
        int cantidad = fin - inicio;

        VectorXs media = VectorXs::Zero(d);
        for (int i = inicio; i < fin; ++i)
            media += puntos_[indices[i]];
        media /= (float)cantidad;

        VectorXs varianza = VectorXs::Zero(d);
        for (int i = inicio; i < fin; ++i) {
            VectorXs diff = puntos_[indices[i]] - media;
            varianza += diff.cwiseProduct(diff);
        }

        int eje;
        varianza.maxCoeff(&eje);
        return eje;
    }

    void buscarNN(const NodoBallTree* nodo,
                  const VectorXs& consulta,
                  size_t& mejorIndice,
                  float&  mejorDistancia) const
    {
        if (!nodo) return;

        float distCentroide  = (consulta - nodo->centroide).norm();
        float distMinPosible = distCentroide - nodo->radio;

        if (distMinPosible > 0 && distMinPosible >= mejorDistancia)
            return;

        if (nodo->es_hoja()) {
            for (size_t idx : nodo->indices) {
                float dist = (puntos_[idx] - consulta).norm();
                if (dist < mejorDistancia) {
                    mejorDistancia = dist;
                    mejorIndice    = idx;
                }
            }
            return;
        }

        float distIzquierda = (consulta - nodo->izquierda->centroide).norm();
        float distDerecha   = (consulta - nodo->derecha->centroide).norm();

        if (distIzquierda <= distDerecha) {
            buscarNN(nodo->izquierda.get(), consulta, mejorIndice, mejorDistancia);
            buscarNN(nodo->derecha.get(),   consulta, mejorIndice, mejorDistancia);
        } else {
            buscarNN(nodo->derecha.get(),   consulta, mejorIndice, mejorDistancia);
            buscarNN(nodo->izquierda.get(), consulta, mejorIndice, mejorDistancia);
        }
    }

    void buscarKNN(const NodoBallTree* nodo,
                   const VectorXs& consulta,
                   int k,
                   std::vector<std::pair<float, size_t>>& heap) const
    {
        if (!nodo) return;

        float distCentroide  = (consulta - nodo->centroide).norm();
        float distMinPosible = distCentroide - nodo->radio;

        if ((int)heap.size() == k && distMinPosible > 0
            && distMinPosible >= heap.front().first)
            return;

        if (nodo->es_hoja()) {
            for (size_t idx : nodo->indices) {
                float dist = (puntos_[idx] - consulta).norm();
                if ((int)heap.size() < k || dist < heap.front().first) {
                    heap.push_back({dist, idx});
                    std::push_heap(heap.begin(), heap.end(),
                        [](const auto& a, const auto& b) {
                            return a.first < b.first;
                        });
                    if ((int)heap.size() > k) {
                        std::pop_heap(heap.begin(), heap.end(),
                            [](const auto& a, const auto& b) {
                                return a.first < b.first;
                            });
                        heap.pop_back();
                    }
                }
            }
            return;
        }

        float distIzquierda = (consulta - nodo->izquierda->centroide).norm();
        float distDerecha   = (consulta - nodo->derecha->centroide).norm();

        if (distIzquierda <= distDerecha) {
            buscarKNN(nodo->izquierda.get(), consulta, k, heap);
            buscarKNN(nodo->derecha.get(),   consulta, k, heap);
        } else {
            buscarKNN(nodo->derecha.get(),   consulta, k, heap);
            buscarKNN(nodo->izquierda.get(), consulta, k, heap);
        }
    }

    size_t estimarMemoria(const NodoBallTree* nodo) const {
        if (!nodo) return 0;
        size_t bytes = sizeof(NodoBallTree);
        bytes += nodo->centroide.size() * sizeof(float);
        bytes += nodo->indices.size() * sizeof(size_t);
        bytes += estimarMemoria(nodo->izquierda.get());
        bytes += estimarMemoria(nodo->derecha.get());
        return bytes;
    }

}; // fin clase BallTree

#endif // BALLTREE_HPP
