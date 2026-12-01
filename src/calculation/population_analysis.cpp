/**************************************************************************
 *   This file is part of PRAXIS.                                         *
 *                                                                        *
 *   Author: Ivo Filot <ivo@ivofilot.nl>                                  *
 *                                                                        *
 *   PRAXIS is free software:                                             *
 *   you can redistribute it and/or modify it under the terms of the      *
 *   GNU General Public License as published by the Free Software         *
 *   Foundation, either version 3 of the License, or (at your option)     *
 *   any later version.                                                   *
 *                                                                        *
 *   PRAXIS is distributed in the hope that it will be useful,            *
 *   but WITHOUT ANY WARRANTY; without even the implied warranty          *
 *   of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.              *
 *   See the GNU General Public License for more details.                 *
 *                                                                        *
 *   You should have received a copy of the GNU General Public License    *
 *   along with this program.  If not, see http://www.gnu.org/licenses/.  *
 *                                                                        *
 **************************************************************************/

#include "population_analysis.h"

#include <Eigen/Eigenvalues>
#include <stdexcept>

namespace PopulationAnalysis {

namespace {

using Matrix = Eigen::Matrix<double, Eigen::Dynamic, Eigen::Dynamic, Eigen::RowMajor>;

Eigen::Map<const Matrix> matrix(const JobResult& result, const QString& key) {
    const DenseMatrix* m = result.find_matrix(key);
    const auto nbf = (int)result.basis->size();
    if(m == nullptr || m->rows != nbf || m->cols != nbf) {
        throw std::runtime_error(QString("The result file needs the %1 matrix in the working basis.")
                                 .arg(key).toStdString());
    }
    return Eigen::Map<const Matrix>(m->data.data(), nbf, nbf);
}

Matrix overlap_sqrt(const Eigen::Ref<const Matrix>& overlap) {
    Eigen::SelfAdjointEigenSolver<Matrix> solver(overlap);
    if(solver.info() != Eigen::Success) {
        throw std::runtime_error("Could not orthogonalize the overlap matrix.");
    }
    return solver.eigenvectors() * solver.eigenvalues().cwiseMax(0.0).cwiseSqrt().asDiagonal() *
           solver.eigenvectors().transpose();
}

double pair_index(const Matrix& density, const std::vector<int>& ia, const std::vector<int>& ib) {
    double sum = 0.0;
    for(int i : ia) {
        for(int j : ib) {
            sum += density(i, j) * density(j, i);
        }
    }
    return sum;
}

}

std::vector<int> basis_functions_on_atom(const BasisSet& basis, int atom) {
    std::vector<int> result;
    for(size_t i = 0; i < basis.size(); ++i) {
        if(basis[i].atom == atom) {
            result.push_back((int)i);
        }
    }
    return result;
}

PairPopulation evaluate(const JobResult& result, int set_index, int atom_a, int atom_b, Kind kind) {
    const int natoms = (int)result.positions.size();
    if(atom_a < 0 || atom_a >= natoms || atom_b < 0 || atom_b >= natoms) {
        throw std::runtime_error("Invalid atom index.");
    }
    if(atom_a == atom_b) {
        throw std::runtime_error("Population analysis requires two distinct atoms.");
    }
    if(set_index < 0 || set_index >= (int)result.orbital_sets.size()) {
        throw std::runtime_error("Invalid orbital set.");
    }
    if(result.has_salcs()) {
        throw std::runtime_error("Atom-pair analysis requires a basis assigned to individual atoms.");
    }

    const OrbitalSet& set = result.orbital_sets[set_index];
    const QString suffix = set.spin == "alpha" ? "_alpha" : (set.spin == "beta" ? "_beta" : "");

    PairPopulation pop;
    pop.spin_factor = suffix.isEmpty() ? 2.0 : 1.0;
    switch(kind) {
        case Kind::Hamilton:  pop.matrix_key = "fock" + suffix; break;
        case Kind::Overlap:   pop.matrix_key = "overlap"; break;
        case Kind::BondIndex:
        case Kind::Wiberg:    pop.matrix_key = "density" + suffix; break;
    }

    const auto M = matrix(result, pop.matrix_key);
    const std::vector<int> ia = basis_functions_on_atom(*result.basis, atom_a);
    const std::vector<int> ib = basis_functions_on_atom(*result.basis, atom_b);

    pop.values.resize(set.size(), 0.0);
    if(kind == Kind::BondIndex || kind == Kind::Wiberg) {
        const auto S = matrix(result, "overlap");
        const bool wiberg = kind == Kind::Wiberg;
        const Matrix orbital_transform = wiberg ? overlap_sqrt(S) : Matrix(S);
        const auto transform_density = [&](const Eigen::Ref<const Matrix>& P) -> Matrix {
            Matrix transformed = (2.0 / pop.spin_factor) * P * orbital_transform;
            if(wiberg) {
                transformed = (orbital_transform * transformed).eval();
            }
            return transformed;
        };
        const Matrix density = transform_density(M);
        for(size_t k = 0; k < set.size(); ++k) {
            const Eigen::Map<const Eigen::VectorXd> c(set.coefficients[k].data(), M.rows());
            const Eigen::VectorXd transformed = orbital_transform * c;
            double sum = 0.0;
            for(int i : ia) {
                for(int j : ib) {
                    if(wiberg) {
                        sum += transformed[i] * density(i, j) * transformed[j];
                    } else {
                        sum += 0.5 * (c[i] * density(j, i) * transformed[j] +
                                      c[j] * density(i, j) * transformed[i]);
                    }
                }
            }
            pop.values[k] = pop.spin_factor * sum;
            if(set.occupations[k] > 0.0) {
                pop.occupied_sum += pop.values[k];
            }
        }
        if(!suffix.isEmpty()) {
            const auto other = matrix(result, suffix == "_alpha" ? "density_beta" : "density_alpha");
            pop.total_bond_index = pop.occupied_sum + 0.5 * pair_index(transform_density(other), ia, ib);
        }
        return pop;
    }

    for(size_t k = 0; k < set.size(); ++k) {
        const std::vector<double>& c = set.coefficients[k];
        double sum = 0.0;
        for(int i : ia) {
            for(int j : ib) {
                sum += c[i] * M(i, j) * c[j];
            }
        }
        pop.values[k] = pop.spin_factor * sum;
        if(set.occupations[k] > 0.0) {
            pop.occupied_sum += pop.values[k];
        }
    }

    return pop;
}

QString short_name(Kind kind) {
    switch(kind) {
        case Kind::Hamilton:  return "MOHP";
        case Kind::Overlap:   return "MOOP";
        case Kind::BondIndex: return "MOBI (Mayer)";
        case Kind::Wiberg:    return "MOBI (Wiberg)";
    }
    return QString();
}

QString long_name(Kind kind) {
    switch(kind) {
        case Kind::Hamilton:  return "Molecular orbital Hamilton population";
        case Kind::Overlap:   return "Molecular orbital overlap population";
        case Kind::BondIndex: return "Mayer bond index";
        case Kind::Wiberg:    return "Wiberg bond index";
    }
    return QString();
}

QString pyqint_method(Kind kind) {
    if(kind == Kind::BondIndex || kind == Kind::Wiberg) {
        return "mobi";
    }
    return short_name(kind).toLower();
}

int bonding_sign(Kind kind) {
    return kind == Kind::Hamilton ? -1 : 1;
}

QString unit(Kind kind) {
    return kind == Kind::Hamilton ? "Ht" : QString();
}

} // namespace PopulationAnalysis
